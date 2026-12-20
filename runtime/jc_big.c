/* BigInteger, BigDecimal, MathContext and RoundingMode runtime support.
   BigInteger uses a sign plus little-endian base-2^32 magnitude. Decimal
   conversions and multiplication/division are schoolbook sized to the
   workloads the native compiler runs. */
#include "jc.h"
#include "jc_big.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  int sign; /* -1, 0, 1 */
  int n;
  uint32_t *d; /* least significant first */
} JcBig;

typedef struct {
  JcBig *u;
  int32_t scale; /* value = u * 10^-scale */
} JcBigDec;

typedef struct {
  int32_t precision;
  int32_t mode;
} JcMathContext;

static const int32_t BASE = 1000000000;

/* ---------------------------------------------------------- errors/util */

static void throw_arith(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), msg);
}
static void throw_nfe(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), msg);
}
static void throw_npe(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), msg);
}
static void throw_iae(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
}

static int clz32(uint32_t x) {
  int n = 0;
  if (x == 0) return 32;
  while ((x & 0x80000000u) == 0) { x <<= 1; n++; }
  return n;
}
static int ctz32(uint32_t x) {
  int n = 0;
  if (x == 0) return 32;
  while ((x & 1u) == 0) { x >>= 1; n++; }
  return n;
}

/* ----------------------------------------------------------- JcBig core */

static JcBig *big_norm(int sign, uint32_t *d, int n) {
  while (n > 0 && d[n - 1] == 0) n--;
  JcBig *b = (JcBig *)GC_MALLOC(sizeof(JcBig));
  if (n == 0) {
    b->sign = 0;
    b->n = 0;
    b->d = NULL;
    return b;
  }
  b->sign = sign < 0 ? -1 : 1;
  b->n = n;
  b->d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)n);
  memcpy(b->d, d, sizeof(uint32_t) * (size_t)n);
  return b;
}

static JcBig *big_zero_new(void) {
  JcBig *b = (JcBig *)GC_MALLOC(sizeof(JcBig));
  b->sign = 0; b->n = 0; b->d = NULL;
  return b;
}

static JcBig *big_from_u64(uint64_t u, int sign) {
  if (u == 0) return big_zero_new();
  uint32_t d[2];
  d[0] = (uint32_t)u;
  d[1] = (uint32_t)(u >> 32);
  return big_norm(sign, d, d[1] ? 2 : 1);
}

static JcBig *big_from_i64(int64_t v) {
  if (v == 0) return big_zero_new();
  uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
  return big_from_u64(u, v < 0 ? -1 : 1);
}

static JcBig *big_clone(const JcBig *a) {
  if (a->n == 0) return big_zero_new();
  JcBig *r = (JcBig *)GC_MALLOC(sizeof(JcBig));
  r->sign = a->sign; r->n = a->n;
  r->d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)a->n);
  memcpy(r->d, a->d, sizeof(uint32_t) * (size_t)a->n);
  return r;
}

static int big_cmp_mag(const JcBig *a, const JcBig *b) {
  if (a->n != b->n) return a->n < b->n ? -1 : 1;
  for (int i = a->n - 1; i >= 0; i--) {
    if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
  }
  return 0;
}

static int big_cmp_signed(const JcBig *a, const JcBig *b) {
  if (a->sign != b->sign) return a->sign < b->sign ? -1 : 1;
  if (a->sign == 0) return 0;
  int c = big_cmp_mag(a, b);
  return a->sign > 0 ? c : -c;
}

static JcBig *big_add_mag(const JcBig *a, const JcBig *b) {
  int n = (a->n > b->n ? a->n : b->n) + 1;
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)n);
  uint64_t carry = 0;
  for (int i = 0; i < n; i++) {
    uint64_t s = carry;
    if (i < a->n) s += a->d[i];
    if (i < b->n) s += b->d[i];
    d[i] = (uint32_t)s;
    carry = s >> 32;
  }
  return big_norm(1, d, n);
}

/* |a| >= |b| */
static JcBig *big_sub_mag(const JcBig *a, const JcBig *b) {
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)a->n);
  int64_t borrow = 0;
  for (int i = 0; i < a->n; i++) {
    int64_t v = (int64_t)a->d[i] - borrow - (i < b->n ? (int64_t)b->d[i] : 0);
    if (v < 0) { v += 0x100000000LL; borrow = 1; } else borrow = 0;
    d[i] = (uint32_t)v;
  }
  return big_norm(1, d, a->n);
}

static JcBig *big_neg(const JcBig *a) {
  if (a->sign == 0) return big_zero_new();
  JcBig *r = big_clone(a);
  r->sign = -a->sign;
  return r;
}
static JcBig *big_abs(const JcBig *a) {
  if (a->sign >= 0) return big_clone(a);
  return big_neg(a);
}

static JcBig *big_add_signed(const JcBig *a, const JcBig *b) {
  if (a->sign == 0) return big_clone(b);
  if (b->sign == 0) return big_clone(a);
  if (a->sign == b->sign) {
    JcBig *m = big_add_mag(a, b);
    m->sign = a->sign;
    return m;
  }
  int c = big_cmp_mag(a, b);
  if (c == 0) return big_zero_new();
  if (c > 0) {
    JcBig *m = big_sub_mag(a, b);
    m->sign = a->sign;
    return m;
  }
  JcBig *m = big_sub_mag(b, a);
  m->sign = b->sign;
  return m;
}

static JcBig *big_mul_mag(const JcBig *a, const JcBig *b) {
  if (a->n == 0 || b->n == 0) return big_zero_new();
  int rn = a->n + b->n + 1;
  uint32_t *r = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)rn);
  memset(r, 0, sizeof(uint32_t) * (size_t)rn);
  for (int i = 0; i < a->n; i++) {
    uint64_t carry = 0;
    for (int j = 0; j < b->n; j++) {
      uint64_t cur = (uint64_t)a->d[i] * b->d[j] + r[i + j] + carry;
      r[i + j] = (uint32_t)cur;
      carry = cur >> 32;
    }
    int k = i + b->n;
    while (carry) {
      uint64_t cur = (uint64_t)r[k] + carry;
      r[k] = (uint32_t)cur;
      carry = cur >> 32;
      k++;
    }
  }
  return big_norm(1, r, rn);
}

static JcBig *big_mul_signed(const JcBig *a, const JcBig *b) {
  if (a->sign == 0 || b->sign == 0) return big_zero_new();
  JcBig *m = big_mul_mag(a, b);
  m->sign = a->sign * b->sign;
  return m;
}

static JcBig *big_mul_u32(const JcBig *a, uint32_t m) {
  if (a->sign == 0 || m == 0) return big_zero_new();
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(a->n + 1));
  uint64_t carry = 0;
  for (int i = 0; i < a->n; i++) {
    uint64_t cur = (uint64_t)a->d[i] * m + carry;
    d[i] = (uint32_t)cur;
    carry = cur >> 32;
  }
  d[a->n] = (uint32_t)carry;
  JcBig *r = big_norm(a->sign, d, a->n + 1);
  return r;
}

static JcBig *big_mul_add_signed(const JcBig *a, uint32_t m, uint32_t add) {
  int n = a->n;
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(n + 2));
  uint64_t carry = add;
  for (int i = 0; i < n; i++) {
    uint64_t cur = (uint64_t)a->d[i] * m + carry;
    d[i] = (uint32_t)cur;
    carry = cur >> 32;
  }
  int rn = n;
  while (carry) {
    d[rn++] = (uint32_t)carry;
    carry >>= 32;
  }
  if (rn == 0) { d[0] = 0; rn = 1; }
  int sign = a->sign;
  if (sign == 0 && add != 0) sign = 1;
  return big_norm(sign, d, rn);
}

static JcBig *big_div_small(const JcBig *a, uint32_t div, uint32_t *rem) {
  if (a->sign == 0) { if (rem) *rem = 0; return big_zero_new(); }
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)a->n);
  uint64_t r = 0;
  for (int i = a->n - 1; i >= 0; i--) {
    uint64_t cur = (r << 32) | a->d[i];
    d[i] = (uint32_t)(cur / div);
    r = cur % div;
  }
  if (rem) *rem = (uint32_t)r;
  JcBig *q = big_norm(a->sign, d, a->n);
  return q;
}

/* Knuth algorithm D on magnitudes. */
static void big_divmod_mag(const JcBig *a0, const JcBig *b0, JcBig **qout, JcBig **rout) {
  JcBig *a = (JcBig *)a0;
  JcBig *b = (JcBig *)b0;
  if (b->n == 0) throw_arith("BigInteger divide by zero");
  if (a->n == 0 || big_cmp_mag(a, b) < 0) {
    if (qout) *qout = big_zero_new();
    if (rout) *rout = big_clone(a);
    return;
  }
  if (b->n == 1) {
    uint32_t *qd = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)a->n);
    uint64_t rem = 0;
    for (int i = a->n - 1; i >= 0; i--) {
      uint64_t cur = (rem << 32) | a->d[i];
      qd[i] = (uint32_t)(cur / b->d[0]);
      rem = cur % b->d[0];
    }
    if (qout) *qout = big_norm(1, qd, a->n);
    if (rout) *rout = big_from_u64(rem, 1);
    return;
  }
  int n = b->n;
  int m = a->n - n;
  int s = clz32(b->d[n - 1]);
  uint32_t *u = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(a->n + 1));
  uint32_t *v = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)n);
  if (s == 0) {
    memcpy(v, b->d, sizeof(uint32_t) * (size_t)n);
    memcpy(u, a->d, sizeof(uint32_t) * (size_t)a->n);
    u[a->n] = 0;
  } else {
    uint32_t carry = 0;
    for (int i = 0; i < n; i++) {
      uint64_t t = ((uint64_t)b->d[i] << s) | carry;
      v[i] = (uint32_t)t;
      carry = (uint32_t)(t >> 32);
    }
    carry = 0;
    for (int i = 0; i < a->n; i++) {
      uint64_t t = ((uint64_t)a->d[i] << s) | carry;
      u[i] = (uint32_t)t;
      carry = (uint32_t)(t >> 32);
    }
    u[a->n] = carry;
  }
  uint32_t *qd = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(m + 1));
  for (int j = m; j >= 0; j--) {
    uint64_t numerator = ((uint64_t)u[j + n] << 32) | u[j + n - 1];
    uint64_t qhat = numerator / v[n - 1];
    uint64_t rhat = numerator % v[n - 1];
    while (qhat >= 0x100000000ULL ||
           qhat * v[n - 2] > (((rhat << 32) | u[j + n - 2]))) {
      qhat--;
      rhat += v[n - 1];
      if (rhat >= 0x100000000ULL) break;
    }
    uint64_t borrow = 0;
    for (int i = 0; i < n; i++) {
      uint64_t prod = qhat * v[i] + borrow;
      uint32_t plo = (uint32_t)prod;
      borrow = prod >> 32;
      if (u[j + i] < plo) {
        u[j + i] = (uint32_t)((uint64_t)u[j + i] + 0x100000000ULL - plo);
        borrow++;
      } else {
        u[j + i] -= plo;
      }
    }
    int neg = 0;
    if ((uint64_t)u[j + n] < borrow) {
      u[j + n] = (uint32_t)((uint64_t)u[j + n] + 0x100000000ULL - borrow);
      neg = 1;
    } else {
      u[j + n] -= (uint32_t)borrow;
    }
    if (neg) {
      qhat--;
      uint64_t carry = 0;
      for (int i = 0; i < n; i++) {
        uint64_t t = (uint64_t)u[j + i] + v[i] + carry;
        u[j + i] = (uint32_t)t;
        carry = t >> 32;
      }
      u[j + n] += (uint32_t)carry;
    }
    qd[j] = (uint32_t)qhat;
  }
  if (qout) *qout = big_norm(1, qd, m + 1);
  uint32_t *rd = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)n);
  if (s == 0) {
    memcpy(rd, u, sizeof(uint32_t) * (size_t)n);
  } else {
    for (int i = 0; i < n; i++) {
      uint32_t hi = (i + 1 < n) ? u[i + 1] : u[n];
      rd[i] = (u[i] >> s) | (hi << (32 - s));
    }
  }
  if (rout) *rout = big_norm(1, rd, n);
}

static void big_divmod_signed(const JcBig *a, const JcBig *b, JcBig **q, JcBig **r) {
  if (b->sign == 0) throw_arith("BigInteger divide by zero");
  JcBig aa = {1, a->n, a->d};
  JcBig bb = {1, b->n, b->d};
  JcBig *qm = NULL, *rm = NULL;
  big_divmod_mag(&aa, &bb, &qm, &rm);
  if (qm->n) qm->sign = a->sign * b->sign;
  if (rm->n) rm->sign = a->sign;
  if (q) *q = qm;
  if (r) *r = rm;
}

/* ---------------------------------------------------- shifts & bit logic */

static JcBig *big_shl_mag(const JcBig *a, uint32_t bits) {
  if (a->n == 0) return big_zero_new();
  uint32_t words = bits >> 5;
  uint32_t rem = bits & 31;
  int rn = a->n + (int)words + (rem ? 1 : 0);
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(rn ? rn : 1));
  memset(d, 0, sizeof(uint32_t) * (size_t)(rn ? rn : 1));
  for (int i = 0; i < a->n; i++) {
    uint64_t t = ((uint64_t)a->d[i]) << rem;
    d[i + words] |= (uint32_t)t;
    if (rem) d[i + words + 1] |= (uint32_t)(t >> 32);
  }
  return big_norm(a->sign, d, rn);
}

static JcBig *big_shr_mag(const JcBig *a, uint32_t bits) {
  if (a->n == 0) return big_zero_new();
  uint32_t words = bits >> 5;
  uint32_t rem = bits & 31;
  if ((int)words >= a->n) return big_zero_new();
  int rn = a->n - (int)words;
  uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)rn);
  if (rem == 0) {
    memcpy(d, a->d + words, sizeof(uint32_t) * (size_t)rn);
  } else {
    for (int i = 0; i < rn; i++) {
      uint32_t lo = a->d[i + words] >> rem;
      uint32_t hi = (i + words + 1 < a->n) ? (a->d[i + words + 1] << (32 - rem)) : 0;
      d[i] = lo | hi;
    }
  }
  return big_norm(a->sign, d, rn);
}

static JcBig *big_shr_signed(const JcBig *a, int32_t n);

static JcBig *big_shl_signed(const JcBig *a, int32_t n) {
  if (n == 0) return big_clone(a);
  if (n < 0) {
    uint32_t k = (uint32_t)(-(int64_t)n);
    return big_shr_signed(a, (int32_t)k);
  }
  return big_shl_mag(a, (uint32_t)n);
}

static JcBig *big_shr_positive(const JcBig *a, uint32_t bits) {
  if (a->sign >= 0) return big_shr_mag(a, bits);
  /* arithmetic shift: floor(-m / 2^bits) = -(floor((m-1)/2^bits)+1) */
  JcBig *m = big_sub_mag(a, big_from_i64(1));
  JcBig *q = big_shr_mag(m, bits);
  JcBig *one = big_from_i64(1);
  JcBig *r = big_add_mag(q, one);
  r->sign = r->n ? -1 : 0;
  return r;
}

static JcBig *big_shr_signed(const JcBig *a, int32_t n) {
  if (n == 0) return big_clone(a);
  if (n < 0) return big_shl_mag(a, (uint32_t)(-(int64_t)n));
  if (a->sign >= 0) {
    if ((uint64_t)a->n * 32 <= (uint64_t)n) return big_zero_new();
    return big_shr_mag(a, (uint32_t)n);
  } else {
    JcBig *m = big_sub_mag(a, big_from_i64(1));
    if ((uint64_t)m->n * 32 <= (uint64_t)n) {
      return big_from_i64(-1);
    }
    JcBig *q = big_shr_mag(m, (uint32_t)n);
    JcBig *r = big_add_mag(q, big_from_i64(1));
    r->sign = r->n ? -1 : 0;
    return r;
  }
}

static int big_get_bit_mag(const JcBig *a, uint32_t bit) {
  uint32_t w = bit >> 5, b = bit & 31;
  if ((int)w >= a->n) return 0;
  return (a->d[w] >> b) & 1u;
}

static JcBig *big_bitop(const JcBig *a, const JcBig *b, char op) {
  int L = (a->n > b->n ? a->n : b->n) + 1;
  uint32_t *A = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)L);
  uint32_t *B = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)L);
  uint32_t *C = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)L);
  memset(A, 0, sizeof(uint32_t) * (size_t)L);
  memset(B, 0, sizeof(uint32_t) * (size_t)L);
  for (int i = 0; i < a->n; i++) A[i] = a->d[i];
  for (int i = 0; i < b->n; i++) B[i] = b->d[i];
  if (a->sign < 0) {
    uint64_t carry = 1;
    for (int i = 0; i < L; i++) {
      uint64_t t = (uint64_t)(~A[i] & 0xffffffffu) + carry;
      A[i] = (uint32_t)t;
      carry = t >> 32;
    }
  }
  if (b->sign < 0) {
    uint64_t carry = 1;
    for (int i = 0; i < L; i++) {
      uint64_t t = (uint64_t)(~B[i] & 0xffffffffu) + carry;
      B[i] = (uint32_t)t;
      carry = t >> 32;
    }
  }
  for (int i = 0; i < L; i++) {
    if (op == '&') C[i] = A[i] & B[i];
    else if (op == '|') C[i] = A[i] | B[i];
    else if (op == '^') C[i] = A[i] ^ B[i];
    else if (op == 'a') C[i] = A[i] & ~B[i];
  }
  int neg = (C[L - 1] & 0x80000000u) != 0;
  if (neg) {
    uint64_t carry = 1;
    for (int i = 0; i < L; i++) {
      uint64_t t = (uint64_t)(~C[i] & 0xffffffffu) + carry;
      C[i] = (uint32_t)t;
      carry = t >> 32;
    }
  }
  return big_norm(neg ? -1 : 1, C, L);
}

static int big_bitlen_mag(const JcBig *a) {
  if (a->n == 0) return 0;
  return (a->n - 1) * 32 + (32 - clz32(a->d[a->n - 1]));
}

static JcBig *big_pow_u32(const JcBig *base, uint32_t exp) {
  JcBig *res = big_from_i64(1);
  JcBig *b = big_clone(base);
  while (exp > 0) {
    if (exp & 1u) res = big_mul_signed(res, b);
    exp >>= 1;
    if (exp) b = big_mul_signed(b, b);
  }
  return res;
}

static JcBig *big_pow10(int k) {
  if (k <= 0) return big_from_i64(1);
  JcBig *r = big_from_i64(1);
  while (k >= 9) { r = big_mul_u32(r, BASE); k -= 9; }
  while (k > 0) { r = big_mul_u32(r, 10); k--; }
  return r;
}

static JcBig *big_mul_pow10(const JcBig *a, int k) {
  if (a->sign == 0) return big_zero_new();
  if (k <= 0) return big_clone(a);
  JcBig *r = big_clone(a);
  while (k >= 9) { r = big_mul_u32(r, BASE); k -= 9; }
  while (k > 0) { r = big_mul_u32(r, 10); k--; }
  return r;
}

static JcBig *big_isqrt(const JcBig *n) {
  if (n->sign == 0) return big_zero_new();
  int bits = big_bitlen_mag(n);
  uint32_t sh = (uint32_t)((bits + 1) / 2);
  JcBig *one = big_from_i64(1);
  JcBig *x = big_shl_mag(one, sh);
  for (;;) {
    JcBig *q = NULL, *r = NULL;
    big_divmod_mag(n, x, &q, &r);
    JcBig *sum = big_add_mag(x, q);
    JcBig *y = big_shr_mag(sum, 1);
    if (big_cmp_mag(y, x) >= 0) break;
    x = y;
  }
  return x;
}

/* decimal digits count of |a| (zero -> 1) */
static int big_digits10(const JcBig *a) {
  if (a->n == 0) return 1;
  JcBig *t = big_clone(a);
  int chunks = 0;
  uint32_t last = 0;
  while (t->n > 0) {
    uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)t->n);
    uint64_t r = 0;
    for (int i = t->n - 1; i >= 0; i--) {
      uint64_t cur = (r << 32) | t->d[i];
      d[i] = (uint32_t)(cur / BASE);
      r = cur % BASE;
    }
    last = (uint32_t)r;
    chunks++;
    t = big_norm(1, d, t->n);
  }
  int top = 0;
  uint32_t v = last;
  while (v > 0) { top++; v /= 10; }
  if (top == 0) top = 1;
  return (chunks - 1) * 9 + top;
}

static char *big_to_cstr(const JcBig *a) {
  if (a->sign == 0) {
    char *z = (char *)GC_MALLOC(2);
    z[0] = '0'; z[1] = 0;
    return z;
  }
  int cap = a->n * 2 + 4;
  uint32_t *chunks = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)cap);
  int nc = 0;
  JcBig *t = big_clone(a);
  while (t->n > 0) {
    uint32_t *d = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)t->n);
    uint64_t r = 0;
    for (int i = t->n - 1; i >= 0; i--) {
      uint64_t cur = (r << 32) | t->d[i];
      d[i] = (uint32_t)(cur / BASE);
      r = cur % BASE;
    }
    chunks[nc++] = (uint32_t)r;
    t = big_norm(1, d, t->n);
  }
  char *out = (char *)GC_MALLOC((size_t)nc * 9 + 3);
  int p = 0;
  if (a->sign < 0) out[p++] = '-';
  for (int i = nc - 1; i >= 0; i--) {
    if (i == nc - 1) p += snprintf(out + p, (size_t)nc * 9 + 3 - (size_t)p, "%u", chunks[i]);
    else p += snprintf(out + p, (size_t)nc * 9 + 3 - (size_t)p, "%09u", chunks[i]);
  }
  out[p] = 0;
  return out;
}

/* parse magnitude/sign from UTF-16 chars [start,end) in radix */
static JcBig *big_parse_chars(const uint16_t *chars, int start, int end, int radix,
                              const char *orig, int origlen, int *ok) {
  *ok = 1;
  int i = start;
  int sign = 1;
  if (i < end && (chars[i] == '+' || chars[i] == '-')) {
    if (chars[i] == '-') sign = -1;
    i++;
  }
  if (i >= end) { *ok = 0; return NULL; }
  JcBig *r = big_zero_new();
  int any = 0;
  for (; i < end; i++) {
    uint32_t c = chars[i];
    int dig = -1;
    if (c >= '0' && c <= '9') dig = (int)(c - '0');
    else if (c >= 'a' && c <= 'z') dig = (int)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'Z') dig = (int)(c - 'A' + 10);
    if (dig < 0 || dig >= radix) {
      (void)orig; (void)origlen;
      *ok = 0;
      return NULL;
    }
    any = 1;
    r = big_mul_add_signed(r, (uint32_t)radix, (uint32_t)dig);
  }
  if (!any) { *ok = 0; return NULL; }
  if (r->sign != 0) r->sign = sign;
  return r;
}

static int64_t chars_to_cstr(const uint16_t *chars, int len) {
  char *buf = (char *)GC_MALLOC((size_t)len + 1);
  for (int i = 0; i < len; i++) buf[i] = chars[i] < 128 ? (char)chars[i] : '?';
  buf[len] = 0;
  return jc_string_from_utf8(buf, len);
}

static void nfe_input(const uint16_t *chars, int len) {
  int64_t s = chars_to_cstr(chars, len);
  jc_string *str = (jc_string *)(intptr_t)s;
  char *tmp = (char *)GC_MALLOC((size_t)str->length + 32);
  int p = snprintf(tmp, (size_t)str->length + 32, "For input string: \"");
  for (int i = 0; i < str->length && i < 200; i++) tmp[p++] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  tmp[p++] = '"'; tmp[p] = 0;
  throw_nfe(tmp);
}

/* --------------------------------------------------------- object wrap */

static JcBig *big_of(int64_t o) {
  if (o == 0) throw_npe("null BigInteger");
  return *(JcBig **)((char *)(intptr_t)o + 8);
}
static JcBigDec *dec_of(int64_t o) {
  if (o == 0) throw_npe("null BigDecimal");
  return *(JcBigDec **)((char *)(intptr_t)o + 8);
}
static JcMathContext *mc_of(int64_t o) {
  if (o == 0) throw_npe("null MathContext");
  return *(JcMathContext **)((char *)(intptr_t)o + 8);
}
static int32_t mode_of_obj(int64_t o) {
  if (o == 0) throw_npe("null RoundingMode");
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (obj->klass && obj->klass->name && strcmp(obj->klass->name, "java/math/RoundingMode") == 0) {
    return jc_enum_ordinal(o);
  }
  return (int32_t)o;
}

static int64_t make_big(JcBig *b) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigInteger"));
  *(void **)((char *)o + 8) = b;
  return (int64_t)(intptr_t)o;
}
static int64_t make_dec(JcBigDec *d) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigDecimal"));
  *(void **)((char *)o + 8) = d;
  return (int64_t)(intptr_t)o;
}
static int64_t make_mc(JcMathContext *m) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/MathContext"));
  *(void **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

static JcBigDec *dec_new(JcBig *u, int64_t scale) {
  if (scale < INT32_MIN || scale > INT32_MAX) throw_arith("Scale out of range");
  JcBigDec *d = (JcBigDec *)GC_MALLOC(sizeof(JcBigDec));
  d->u = u;
  d->scale = (int32_t)scale;
  return d;
}
static int64_t make_dec_u(JcBig *u, int64_t scale) { return make_dec(dec_new(u, scale)); }

/* ---------------------------------------------------- cached constants */

static int64_t g_big_zero, g_big_one, g_big_two, g_big_ten;
static int64_t g_dec_zero, g_dec_one, g_dec_ten;
static int64_t g_mc_const[4];
static int64_t g_rm_const[8];

int64_t jc_bigint_zero(void) {
  if (!g_big_zero) g_big_zero = make_big(big_zero_new());
  return g_big_zero;
}
int64_t jc_bigint_one(void) {
  if (!g_big_one) g_big_one = make_big(big_from_i64(1));
  return g_big_one;
}
int64_t jc_bigint_two(void) {
  if (!g_big_two) g_big_two = make_big(big_from_i64(2));
  return g_big_two;
}
int64_t jc_bigint_ten(void) {
  if (!g_big_ten) g_big_ten = make_big(big_from_i64(10));
  return g_big_ten;
}
int64_t jc_bigdec_zero(void) {
  if (!g_dec_zero) g_dec_zero = make_dec_u(big_zero_new(), 0);
  return g_dec_zero;
}
int64_t jc_bigdec_one(void) {
  if (!g_dec_one) g_dec_one = make_dec_u(big_from_i64(1), 0);
  return g_dec_one;
}
int64_t jc_bigdec_ten(void) {
  if (!g_dec_ten) g_dec_ten = make_dec_u(big_from_i64(10), 0);
  return g_dec_ten;
}

/* ========================================================== BigInteger */

void jc_bigint_init(int64_t self, int64_t strval) {
  if (self == 0) throw_npe("null BigInteger");
  if (strval == 0) throw_npe("Cannot invoke BigInteger(String) with null");
  jc_string *s = (jc_string *)(intptr_t)strval;
  int ok = 0;
  JcBig *b = big_parse_chars(s->chars, 0, s->length, 10, NULL, 0, &ok);
  if (!ok) nfe_input(s->chars, s->length);
  *(void **)((char *)(intptr_t)self + 8) = b;
}

void jc_bigint_init_radix(int64_t self, int64_t strval, int32_t radix) {
  if (self == 0) throw_npe("null BigInteger");
  if (strval == 0) throw_npe("Cannot invoke BigInteger(String,int) with null");
  if (radix < 2 || radix > 36) throw_nfe("Radix out of range");
  jc_string *s = (jc_string *)(intptr_t)strval;
  int ok = 0;
  JcBig *b = big_parse_chars(s->chars, 0, s->length, radix, NULL, 0, &ok);
  if (!ok) nfe_input(s->chars, s->length);
  *(void **)((char *)(intptr_t)self + 8) = b;
}

static JcBig *big_from_byte_array(jc_array *arr, int signed_mode) {
  if (arr == NULL) throw_npe("null byte array");
  int len = arr->length;
  if (len == 0) throw_nfe("Zero length BigInteger");
  unsigned char *data = (unsigned char *)arr->data;
  if (!signed_mode) {
    int sign = (data[0] & 0x80) ? -1 : 1;
    unsigned char *tmp = (unsigned char *)GC_MALLOC((size_t)len);
    memcpy(tmp, data, (size_t)len);
    if (sign < 0) {
      int carry = 1;
      for (int i = len - 1; i >= 0; i--) {
        int v = (~tmp[i] & 0xff) + carry;
        tmp[i] = (unsigned char)(v & 0xff);
        carry = v >> 8;
      }
    }
    JcBig *r = big_zero_new();
    for (int i = 0; i < len; i++) {
      r = big_mul_add_signed(r, 256, tmp[i]);
      if (r->sign == 0 && tmp[i] != 0) r->sign = 1;
    }
    if (r->sign != 0) r->sign = sign;
    return r;
  }
  JcBig *r = big_zero_new();
  for (int i = 0; i < len; i++) {
    r = big_mul_add_signed(r, 256, data[i]);
    if (r->sign == 0 && data[i] != 0) r->sign = 1;
  }
  return r;
}

void jc_bigint_init_bytes(int64_t self, int64_t arr) {
  if (self == 0) throw_npe("null BigInteger");
  JcBig *b = big_from_byte_array((jc_array *)(intptr_t)arr, 0);
  *(void **)((char *)(intptr_t)self + 8) = b;
}

void jc_bigint_init_sign_bytes(int64_t self, int32_t signum, int64_t arr) {
  if (self == 0) throw_npe("null BigInteger");
  if (signum < -1 || signum > 1) throw_nfe("Invalid signum value");
  if (arr == 0) throw_npe("null byte array");
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length == 0) throw_nfe("Zero length BigInteger");
  unsigned char *data = (unsigned char *)a->data;
  int allzero = 1;
  for (int i = 0; i < a->length; i++) if (data[i] != 0) { allzero = 0; break; }
  if (signum == 0 && !allzero) throw_nfe("signum-magnitude mismatch");
  if (allzero) {
    *(void **)((char *)(intptr_t)self + 8) = big_zero_new();
    return;
  }
  JcBig *b = big_from_byte_array(a, 1);
  if (signum < 0) b->sign = -1;
  *(void **)((char *)(intptr_t)self + 8) = b;
}

int64_t jc_bigint_valueOf(int64_t v) { return make_big(big_from_i64(v)); }

int32_t jc_bigint_bitLength(int64_t o) {
  JcBig *b = big_of(o);
  if (b->sign >= 0) return big_bitlen_mag(b);
  JcBig *m1 = big_sub_mag(b, big_from_i64(1));
  return big_bitlen_mag(m1);
}

int32_t jc_bigint_bitCount(int64_t o) {
  JcBig *b = big_of(o);
  if (b->sign < 0) {
    JcBig *m = big_sub_mag(b, big_from_i64(1));
    int c = 0;
    for (int i = 0; i < m->n; i++) {
      uint32_t v = m->d[i];
      while (v) { v &= v - 1; c++; }
    }
    return c;
  }
  int c = 0;
  for (int i = 0; i < b->n; i++) {
    uint32_t v = b->d[i];
    while (v) { v &= v - 1; c++; }
  }
  return c;
}

int32_t jc_bigint_getLowestSetBit(int64_t o) {
  JcBig *b = big_of(o);
  if (b->sign == 0) return -1;
  JcBig *a = big_abs(b);
  for (int i = 0; i < a->n; i++) {
    if (a->d[i] != 0) return i * 32 + ctz32(a->d[i]);
  }
  return -1;
}

int32_t jc_bigint_intValue(int64_t o) {
  JcBig *b = big_of(o);
  if (b->n == 0) return 0;
  uint32_t low = b->d[0];
  if (b->sign < 0) low = (uint32_t)(-(int64_t)low);
  return (int32_t)low;
}

int64_t jc_bigint_longValue(int64_t o) {
  JcBig *b = big_of(o);
  uint64_t v = b->n > 0 ? b->d[0] : 0;
  if (b->n > 1) v |= (uint64_t)b->d[1] << 32;
  if (b->sign < 0) v = (uint64_t)(-(int64_t)v);
  return (int64_t)v;
}

int32_t jc_bigint_shortValue(int64_t o) { return (int16_t)jc_bigint_intValue(o); }
int32_t jc_bigint_byteValue(int64_t o) { return (int8_t)jc_bigint_intValue(o); }

static int64_t big_to_double_bits(const JcBig *b) {
  char *s = big_to_cstr(b);
  double d = strtod(s, NULL);
  int64_t bits = 0;
  memcpy(&bits, &d, 8);
  return bits;
}
int64_t jc_bigint_doubleValue(int64_t o) { return big_to_double_bits(big_of(o)); }
int64_t jc_bigint_floatValue(int64_t o) {
  char *s = big_to_cstr(big_of(o));
  float f = strtof(s, NULL);
  uint32_t u = 0;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

int64_t jc_bigint_toString(int64_t o) {
  char *s = big_to_cstr(big_of(o));
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

int64_t jc_bigint_toString_radix(int64_t o, int32_t radix) {
  if (radix < 2 || radix > 36) radix = 10;
  if (radix == 10) return jc_bigint_toString(o);
  JcBig *b = big_of(o);
  if (b->sign == 0) return jc_string_from_utf8("0", 1);
  const char *digits = "0123456789abcdefghijklmnopqrstuvwxyz";
  int cap = b->n * 32 + 4;
  char *buf = (char *)GC_MALLOC((size_t)cap);
  int p = 0;
  if (b->sign < 0) buf[p++] = '-';
  JcBig *t = big_abs(b);
  char *rev = (char *)GC_MALLOC((size_t)cap);
  int rn = 0;
  while (t->n > 0) {
    uint32_t rem = 0;
    t = big_div_small(t, (uint32_t)radix, &rem);
    rev[rn++] = digits[rem];
  }
  for (int i = rn - 1; i >= 0; i--) buf[p++] = rev[i];
  return jc_string_from_utf8(buf, p);
}

int64_t jc_bigint_add(int64_t o, int64_t other) { return make_big(big_add_signed(big_of(o), big_of(other))); }
int64_t jc_bigint_subtract(int64_t o, int64_t other) { return make_big(big_add_signed(big_of(o), big_neg(big_of(other)))); }
int64_t jc_bigint_multiply(int64_t o, int64_t other) { return make_big(big_mul_signed(big_of(o), big_of(other))); }
int64_t jc_bigint_divide(int64_t o, int64_t other) {
  JcBig *q = NULL;
  big_divmod_signed(big_of(o), big_of(other), &q, NULL);
  return make_big(q);
}
int64_t jc_bigint_remainder(int64_t o, int64_t other) {
  JcBig *r = NULL;
  big_divmod_signed(big_of(o), big_of(other), NULL, &r);
  return make_big(r);
}
int64_t jc_bigint_mod(int64_t o, int64_t other) {
  JcBig *b = big_of(other);
  if (b->sign == 0) throw_arith("BigInteger divide by zero");
  if (b->sign < 0) throw_arith("BigInteger: modulus not positive");
  JcBig *r = NULL;
  big_divmod_signed(big_of(o), b, NULL, &r);
  if (r->sign < 0) r = big_add_signed(r, b);
  return make_big(r);
}
int64_t jc_bigint_divideAndRemainder(int64_t o, int64_t other) {
  JcBig *q = NULL, *r = NULL;
  big_divmod_signed(big_of(o), big_of(other), &q, &r);
  jc_class *k = jc_class_for_name("[Ljava/math/BigInteger;");
  jc_array *arr = (jc_array *)jc_newarray(k, 2, 8);
  jc_arr_store(arr, 0, make_big(q), JC_EL_REF);
  jc_arr_store(arr, 1, make_big(r), JC_EL_REF);
  return (int64_t)(intptr_t)arr;
}
int64_t jc_bigint_pow(int64_t o, int32_t exp) {
  if (exp < 0) throw_arith("Negative exponent");
  return make_big(big_pow_u32(big_of(o), (uint32_t)exp));
}

static JcBig *big_gcd_mag(JcBig *a, JcBig *b) {
  a = big_abs(a); b = big_abs(b);
  while (b->sign != 0) {
    JcBig *r = NULL;
    big_divmod_mag(a, b, NULL, &r);
    a = b;
    b = r;
  }
  return a;
}

int64_t jc_bigint_gcd(int64_t o, int64_t other) {
  JcBig *g = big_gcd_mag(big_of(o), big_of(other));
  return make_big(g);
}

int64_t jc_bigint_abs(int64_t o) { return make_big(big_abs(big_of(o))); }
int64_t jc_bigint_negate(int64_t o) { return make_big(big_neg(big_of(o))); }
int32_t jc_bigint_signum(int64_t o) { return big_of(o)->sign; }
int32_t jc_bigint_compareTo(int64_t o, int64_t other) { return big_cmp_signed(big_of(o), big_of(other)); }

int32_t jc_bigint_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_object *a = (jc_object *)(intptr_t)o;
  jc_object *b = (jc_object *)(intptr_t)other;
  if (!a->klass || !b->klass || strcmp(a->klass->name, "java/math/BigInteger") != 0 ||
      strcmp(b->klass->name, "java/math/BigInteger") != 0) return 0;
  return big_cmp_signed(big_of(o), big_of(other)) == 0;
}

int32_t jc_bigint_hashCode(int64_t o) {
  JcBig *b = big_of(o);
  uint32_t h = 0;
  for (int i = b->n - 1; i >= 0; i--) h = 31u * h + b->d[i];
  int32_t r = (int32_t)h;
  return b->sign < 0 ? -r : r;
}

int64_t jc_bigint_modPow(int64_t o, int64_t expo, int64_t m) {
  JcBig *base = big_of(o);
  JcBig *exp = big_of(expo);
  JcBig *mod = big_of(m);
  if (exp->sign < 0) throw_arith("Negative exponent");
  if (mod->sign <= 0) throw_arith("BigInteger: modulus not positive");
  JcBig *one = big_from_i64(1);
  if (mod->n == 1 && mod->d[0] == 1) return make_big(big_zero_new());
  JcBig *res = one;
  JcBig *b = NULL;
  big_divmod_signed(base, mod, NULL, &b);
  if (b->sign < 0) b = big_add_signed(b, mod);
  /* Iterate all bits of exponent from LSB to MSB. */
  int nbits = big_bitlen_mag(exp);
  for (int i = 0; i < nbits; i++) {
    if (big_get_bit_mag(exp, (uint32_t)i)) {
      JcBig *prod = big_mul_signed(res, b);
      JcBig *rem = NULL;
      big_divmod_mag(big_abs(prod), mod, NULL, &rem);
      if (prod->sign < 0 && rem->sign != 0) rem = big_add_signed(rem, big_neg(mod));
      res = rem;
    }
    if (i + 1 < nbits) {
      JcBig *sq = big_mul_signed(b, b);
      JcBig *rem = NULL;
      big_divmod_mag(sq, mod, NULL, &rem);
      b = rem;
    }
  }
  return make_big(res);
}

int64_t jc_bigint_modInverse(int64_t o, int64_t m) {
  JcBig *a = big_of(o);
  JcBig *mod = big_of(m);
  if (mod->sign <= 0) throw_arith("BigInteger: modulus not positive");
  if (mod->n == 1 && mod->d[0] == 1) return make_big(big_zero_new());
  JcBig *r = NULL;
  big_divmod_signed(a, mod, NULL, &r);
  if (r->sign < 0) r = big_add_signed(r, mod);
  JcBig *t = big_from_i64(0);
  JcBig *newt = big_from_i64(1);
  JcBig *newr = r;
  JcBig *rr = mod;
  while (newr->sign != 0) {
    JcBig *q = NULL, *rem = NULL;
    big_divmod_mag(rr, newr, &q, &rem);
    JcBig *qt = big_mul_signed(q, newt);
    JcBig *tmp = big_add_signed(t, big_neg(qt));
    t = newt; newt = tmp;
    rr = newr; newr = rem;
  }
  if (!(rr->n == 1 && rr->d[0] == 1)) throw_arith("BigInteger not invertible.");
  if (t->sign < 0) t = big_add_signed(t, mod);
  return make_big(t);
}

int64_t jc_bigint_shiftLeft(int64_t o, int32_t n) { return make_big(big_shl_signed(big_of(o), n)); }
int64_t jc_bigint_shiftRight(int64_t o, int32_t n) { return make_big(big_shr_signed(big_of(o), n)); }

int64_t jc_bigint_and(int64_t o, int64_t other) { return make_big(big_bitop(big_of(o), big_of(other), '&')); }
int64_t jc_bigint_or(int64_t o, int64_t other) { return make_big(big_bitop(big_of(o), big_of(other), '|')); }
int64_t jc_bigint_xor(int64_t o, int64_t other) { return make_big(big_bitop(big_of(o), big_of(other), '^')); }
int64_t jc_bigint_andNot(int64_t o, int64_t other) { return make_big(big_bitop(big_of(o), big_of(other), 'a')); }
int64_t jc_bigint_not(int64_t o) {
  JcBig *b = big_of(o);
  return make_big(big_add_signed(big_neg(b), big_from_i64(-1)));
}

int32_t jc_bigint_testBit(int64_t o, int32_t n) {
  if (n < 0) throw_arith("Negative bit address");
  JcBig *b = big_of(o);
  if (b->sign >= 0) return big_get_bit_mag(b, (uint32_t)n);
  JcBig *m1 = big_sub_mag(b, big_from_i64(1));
  return !big_get_bit_mag(m1, (uint32_t)n);
}

static JcBig *big_bit_set_clear_flip(JcBig *b, int32_t n, int op) {
  if (n < 0) throw_arith("Negative bit address");
  JcBig *mask = big_shl_mag(big_from_i64(1), (uint32_t)n);
  if (op == 0) return big_bitop(b, mask, '|');       /* set */
  if (op == 1) return big_bitop(b, mask, 'a');       /* clear: b & ~mask */
  return big_bitop(b, mask, '^');                    /* flip */
}
int64_t jc_bigint_setBit(int64_t o, int32_t n) { return make_big(big_bit_set_clear_flip(big_of(o), n, 0)); }
int64_t jc_bigint_clearBit(int64_t o, int32_t n) { return make_big(big_bit_set_clear_flip(big_of(o), n, 1)); }
int64_t jc_bigint_flipBit(int64_t o, int32_t n) { return make_big(big_bit_set_clear_flip(big_of(o), n, 2)); }

int64_t jc_bigint_toByteArray(int64_t o) {
  JcBig *b = big_of(o);
  jc_class *k = jc_class_for_name("[B");
  if (b->sign == 0) {
    jc_array *a = (jc_array *)jc_newarray(k, 1, 1);
    ((unsigned char *)a->data)[0] = 0;
    return (int64_t)(intptr_t)a;
  }
  if (b->sign > 0) {
    JcBig *t = big_clone(b);
    int cap = b->n * 5 + 4;
    unsigned char *rev = (unsigned char *)GC_MALLOC((size_t)cap);
    int n = 0;
    while (t->n > 0) {
      uint32_t rem = 0;
      t = big_div_small(t, 256, &rem);
      rev[n++] = (unsigned char)rem;
    }
    while (n > 1 && rev[n - 1] == 0) n--;
    int pad = (rev[n - 1] & 0x80) ? 1 : 0;
    jc_array *a = (jc_array *)jc_newarray(k, n + pad, 1);
    unsigned char *out = (unsigned char *)a->data;
    int p = 0;
    if (pad) out[p++] = 0;
    for (int i = n - 1; i >= 0; i--) out[p++] = rev[i];
    return (int64_t)(intptr_t)a;
  }
  /* negative: two's complement of abs */
  JcBig *m1 = big_sub_mag(b, big_from_i64(1));
  int bl = big_bitlen_mag(m1);
  int nbytes = (bl + 8) / 8;
  if (nbytes < 1) nbytes = 1;
  unsigned char *tmp = (unsigned char *)GC_MALLOC((size_t)nbytes);
  memset(tmp, 0, (size_t)nbytes);
  JcBig *t = big_abs(b);
  int pos = nbytes - 1;
  while (t->n > 0 && pos >= 0) {
    uint32_t rem = 0;
    t = big_div_small(t, 256, &rem);
    tmp[pos--] = (unsigned char)rem;
  }
  int carry = 1;
  for (int i = nbytes - 1; i >= 0; i--) {
    int v = (~tmp[i] & 0xff) + carry;
    tmp[i] = (unsigned char)(v & 0xff);
    carry = v >> 8;
  }
  jc_array *a = (jc_array *)jc_newarray(k, nbytes, 1);
  memcpy(a->data, tmp, (size_t)nbytes);
  return (int64_t)(intptr_t)a;
}

int32_t jc_bigint_intValueExact(int64_t o) {
  JcBig *b = big_of(o);
  if (jc_bigint_bitLength(o) > 31) throw_arith("BigInteger out of int range");
  (void)b;
  return jc_bigint_intValue(o);
}
int64_t jc_bigint_longValueExact(int64_t o) {
  if (jc_bigint_bitLength(o) > 63) throw_arith("BigInteger out of long range");
  return jc_bigint_longValue(o);
}
int32_t jc_bigint_shortValueExact(int64_t o) {
  if (jc_bigint_bitLength(o) > 15) throw_arith("BigInteger out of short range");
  return jc_bigint_intValue(o);
}
int32_t jc_bigint_byteValueExact(int64_t o) {
  if (jc_bigint_bitLength(o) > 7) throw_arith("BigInteger out of byte range");
  return jc_bigint_intValue(o);
}

int64_t jc_bigint_min(int64_t a, int64_t b) { return big_cmp_signed(big_of(a), big_of(b)) <= 0 ? a : b; }
int64_t jc_bigint_max(int64_t a, int64_t b) { return big_cmp_signed(big_of(a), big_of(b)) >= 0 ? a : b; }

/* ========================================================== BigDecimal */

static JcBigDec *dec_parse_string(jc_string *s) {
  const uint16_t *c = s->chars;
  int len = s->length;
  int i = 0, sign = 1;
  if (i < len && (c[i] == '+' || c[i] == '-')) { if (c[i] == '-') sign = -1; i++; }
  JcBig *u = big_zero_new();
  int seenDigit = 0, seenDot = 0;
  int frac = 0;
  int64_t exp = 0;
  int expSign = 1;
  for (; i < len; i++) {
    uint16_t ch = c[i];
    if (ch >= '0' && ch <= '9') {
      seenDigit = 1;
      u = big_mul_add_signed(u, 10, (uint32_t)(ch - '0'));
      if (u->sign == 0 && ch != '0') u->sign = 1;
      if (seenDot) frac++;
    } else if (ch == '.' && !seenDot) {
      seenDot = 1;
    } else if ((ch == 'e' || ch == 'E') && seenDigit) {
      i++;
      if (i < len && (c[i] == '+' || c[i] == '-')) {
        if (c[i] == '-') expSign = -1;
        i++;
      }
      if (i >= len) throw_nfe("Invalid exponent");
      int expDigits = 0;
      while (i < len) {
        if (c[i] < '0' || c[i] > '9') nfe_input(c, len);
        if (exp > 214748364LL) throw_nfe("Exponent overflow");
        exp = exp * 10 + (c[i] - '0');
        expDigits++;
        i++;
      }
      if (expDigits == 0) throw_nfe("Invalid exponent");
      break;
    } else {
      nfe_input(c, len);
    }
  }
  if (!seenDigit) nfe_input(c, len);
  if (sign < 0 && u->sign != 0) u->sign = -1;
  int64_t scale = (int64_t)frac - expSign * exp;
  if (scale < INT32_MIN || scale > INT32_MAX) throw_nfe("Scale out of range");
  return dec_new(u, scale);
}

static JcBigDec *dec_from_i64(int64_t v) { return dec_new(big_from_i64(v), 0); }

void jc_bigdec_init(int64_t self, int64_t strval) {
  if (self == 0) throw_npe("null BigDecimal");
  if (strval == 0) throw_npe("Cannot invoke BigDecimal(String) with null");
  JcBigDec *d = dec_parse_string((jc_string *)(intptr_t)strval);
  *(void **)((char *)(intptr_t)self + 8) = d;
}

static JcBigDec *dec_round_mc(JcBigDec *d, int32_t precision, int mode);

void jc_bigdec_init_mc(int64_t self, int64_t strval, int64_t mc) {
  if (self == 0) throw_npe("null BigDecimal");
  if (strval == 0) throw_npe("Cannot invoke BigDecimal(String,MathContext) with null");
  JcMathContext *m = mc_of(mc);
  JcBigDec *d = dec_parse_string((jc_string *)(intptr_t)strval);
  d = dec_round_mc(d, m->precision, m->mode);
  *(void **)((char *)(intptr_t)self + 8) = d;
}

void jc_bigdec_set_long(int64_t self, int64_t v) {
  if (self == 0) throw_npe("null BigDecimal");
  *(void **)((char *)(intptr_t)self + 8) = dec_from_i64(v);
}

static JcBigDec *dec_from_double_exact(double d) {
  if (isnan(d) || isinf(d)) throw_nfe("Infinite or NaN");
  if (d == 0) return dec_new(big_zero_new(), 0);
  uint64_t bits = 0;
  memcpy(&bits, &d, 8);
  int sign = (bits >> 63) ? -1 : 1;
  int expField = (int)((bits >> 52) & 0x7ff);
  uint64_t frac = bits & ((1ULL << 52) - 1);
  uint64_t sig;
  int exp2;
  if (expField == 0) {
    sig = frac;
    exp2 = 1 - 1023 - 52;
  } else {
    sig = frac | (1ULL << 52);
    exp2 = expField - 1023 - 52;
  }
  if (sig == 0) return dec_new(big_zero_new(), 0);
  while ((sig & 1u) == 0 && exp2 < 0) { sig >>= 1; exp2++; }
  JcBig *u = big_from_u64(sig, sign);
  if (exp2 >= 0) {
    JcBig *p = big_shl_mag(big_from_i64(1), (uint32_t)exp2);
    u = big_mul_signed(u, p);
    return dec_new(u, 0);
  } else {
    int k = -exp2;
    JcBig *pow5 = big_pow_u32(big_from_i64(5), (uint32_t)k);
    u = big_mul_signed(u, pow5);
    return dec_new(u, k);
  }
}

void jc_bigdec_init_double(int64_t self, int64_t bits) {
  if (self == 0) throw_npe("null BigDecimal");
  double d;
  memcpy(&d, &bits, 8);
  *(void **)((char *)(intptr_t)self + 8) = dec_from_double_exact(d);
}

void jc_bigdec_init_bigint(int64_t self, int64_t bi) {
  if (self == 0) throw_npe("null BigDecimal");
  *(void **)((char *)(intptr_t)self + 8) = dec_new(big_clone(big_of(bi)), 0);
}
void jc_bigdec_init_bigint_scale(int64_t self, int64_t bi, int32_t scale) {
  if (self == 0) throw_npe("null BigDecimal");
  *(void **)((char *)(intptr_t)self + 8) = dec_new(big_clone(big_of(bi)), scale);
}
void jc_bigdec_init_bigint_scale_mc(int64_t self, int64_t bi, int32_t scale, int64_t mc) {
  if (self == 0) throw_npe("null BigDecimal");
  JcMathContext *m = mc_of(mc);
  JcBigDec *d = dec_new(big_clone(big_of(bi)), scale);
  d = dec_round_mc(d, m->precision, m->mode);
  *(void **)((char *)(intptr_t)self + 8) = d;
}

int64_t jc_bigdec_toString(int64_t o) {
  JcBigDec *d = dec_of(o);
  JcBig *u = d->u;
  char *digits = big_to_cstr(u);
  int neg = digits[0] == '-';
  const char *dg = neg ? digits + 1 : digits;
  int len = (int)strlen(dg);
  int64_t adj = (int64_t)len - 1 - (int64_t)d->scale;
  int sci = (d->scale < 0) || (adj < -6);
  int cap = len + 32 + (d->scale > 0 ? d->scale : -d->scale > 200 ? 200 : -d->scale);
  if (d->scale > 0 && d->scale < 100000) cap = len + d->scale + 10;
  char *buf = (char *)GC_MALLOC((size_t)cap + 64);
  int p = 0;
  if (neg) buf[p++] = '-';
  if (sci) {
    buf[p++] = dg[0];
    if (len > 1) {
      buf[p++] = '.';
      for (int i = 1; i < len; i++) buf[p++] = dg[i];
    }
    buf[p++] = 'E';
    if (adj >= 0) buf[p++] = '+';
    p += snprintf(buf + p, (size_t)cap + 64 - (size_t)p, "%lld", (long long)adj);
  } else if (d->scale == 0) {
    for (int i = 0; i < len; i++) buf[p++] = dg[i];
  } else if (d->scale > 0) {
    if (len > d->scale) {
      for (int i = 0; i < len - d->scale; i++) buf[p++] = dg[i];
      buf[p++] = '.';
      for (int i = len - d->scale; i < len; i++) buf[p++] = dg[i];
    } else {
      buf[p++] = '0'; buf[p++] = '.';
      for (int i = 0; i < d->scale - len; i++) buf[p++] = '0';
      for (int i = 0; i < len; i++) buf[p++] = dg[i];
    }
  } else {
    for (int i = 0; i < len; i++) buf[p++] = dg[i];
  }
  return jc_string_from_utf8(buf, p);
}

int64_t jc_bigdec_toPlainString(int64_t o) {
  JcBigDec *d = dec_of(o);
  char *digits = big_to_cstr(d->u);
  int neg = digits[0] == '-';
  const char *dg = neg ? digits + 1 : digits;
  int len = (int)strlen(dg);
  int64_t need = (int64_t)len + 32 + (d->scale > 0 ? d->scale : -d->scale);
  if (need < 0 || need > 50000000) need = len + 64;
  char *buf = (char *)GC_MALLOC((size_t)need);
  int p = 0;
  if (neg) buf[p++] = '-';
  if (d->scale <= 0) {
    if (d->u->sign == 0) {
      buf[p++] = '0';
    } else {
      for (int i = 0; i < len; i++) buf[p++] = dg[i];
      for (int i = 0; i < -d->scale; i++) buf[p++] = '0';
    }
  } else if (len > d->scale) {
    for (int i = 0; i < len - d->scale; i++) buf[p++] = dg[i];
    buf[p++] = '.';
    for (int i = len - d->scale; i < len; i++) buf[p++] = dg[i];
  } else {
    buf[p++] = '0'; buf[p++] = '.';
    for (int i = 0; i < d->scale - len; i++) buf[p++] = '0';
    for (int i = 0; i < len; i++) buf[p++] = dg[i];
  }
  return jc_string_from_utf8(buf, p);
}

int64_t jc_bigdec_toEngineeringString(int64_t o) {
  JcBigDec *d = dec_of(o);
  char *digits = big_to_cstr(d->u);
  int neg = digits[0] == '-';
  const char *dg = neg ? digits + 1 : digits;
  int len = (int)strlen(dg);
  int64_t adj = (int64_t)len - 1 - (int64_t)d->scale;
  int sci = (d->scale < 0) || (adj < -6);
  if (!sci) return jc_bigdec_toString(o);
  int64_t sig = adj % 3;
  if (sig < 0) sig += 3;
  int64_t adjusted = adj - sig; /* multiple of 3 */
  int lead = (int)sig + 1;      /* 1..3 digits before decimal */
  char *buf = (char *)GC_MALLOC((size_t)len + 64);
  int p = 0;
  if (neg) buf[p++] = '-';
  if (d->u->sign == 0) {
    if (lead == 1) {
      buf[p++] = '0';
    } else {
      buf[p++] = '0';
      buf[p++] = '.';
      if (lead == 2) buf[p++] = '0';
      buf[p++] = '0';
      adjusted += 3;
    }
  } else if (len <= lead) {
    for (int i = 0; i < len; i++) buf[p++] = dg[i];
    for (int i = len; i < lead; i++) buf[p++] = '0';
  } else {
    for (int i = 0; i < lead; i++) buf[p++] = dg[i];
    buf[p++] = '.';
    for (int i = lead; i < len; i++) buf[p++] = dg[i];
  }
  if (adjusted != 0) {
    buf[p++] = 'E';
    if (adjusted > 0) buf[p++] = '+';
    p += snprintf(buf + p, (size_t)len + 64 - (size_t)p, "%lld", (long long)adjusted);
  }
  return jc_string_from_utf8(buf, p);
}

int32_t jc_bigdec_compareTo(int64_t o, int64_t other) {
  JcBigDec *a = dec_of(o);
  JcBigDec *b = dec_of(other);
  if (a->u->sign != b->u->sign) return a->u->sign < b->u->sign ? -1 : 1;
  if (a->u->sign == 0) return 0;
  int32_t scale = a->scale > b->scale ? a->scale : b->scale;
  JcBig *ad = big_mul_pow10(a->u, scale - a->scale);
  JcBig *bd = big_mul_pow10(b->u, scale - b->scale);
  return big_cmp_signed(ad, bd);
}

int32_t jc_bigdec_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_object *x = (jc_object *)(intptr_t)o;
  jc_object *y = (jc_object *)(intptr_t)other;
  if (!x->klass || !y->klass || strcmp(x->klass->name, "java/math/BigDecimal") != 0 ||
      strcmp(y->klass->name, "java/math/BigDecimal") != 0) return 0;
  JcBigDec *a = dec_of(o);
  JcBigDec *b = dec_of(other);
  if (a->scale != b->scale) return 0;
  return big_cmp_signed(a->u, b->u) == 0;
}

static int32_t big_hashcode(JcBig *b) {
  uint32_t h = 0;
  for (int i = b->n - 1; i >= 0; i--) h = 31u * h + b->d[i];
  int32_t r = (int32_t)h;
  return b->sign < 0 ? -r : r;
}

int32_t jc_bigdec_hashCode(int64_t o) {
  JcBigDec *d = dec_of(o);
  return 31 * big_hashcode(d->u) + d->scale;
}

int32_t jc_bigdec_signum(int64_t o) { return dec_of(o)->u->sign; }
int32_t jc_bigdec_scale(int64_t o) { return dec_of(o)->scale; }
int32_t jc_bigdec_precision(int64_t o) { return big_digits10(dec_of(o)->u); }

int64_t jc_bigdec_unscaledValue(int64_t o) { return make_big(big_clone(dec_of(o)->u)); }

int64_t jc_bigdec_ulp(int64_t o) {
  JcBigDec *d = dec_of(o);
  return make_dec_u(big_from_i64(1), d->scale);
}

static JcBigDec *dec_neg(JcBigDec *a) { return dec_new(big_neg(a->u), a->scale); }
static JcBigDec *dec_absd(JcBigDec *a) { return dec_new(big_abs(a->u), a->scale); }

int64_t jc_bigdec_negate(int64_t o) { return make_dec(dec_neg(dec_of(o))); }
int64_t jc_bigdec_abs(int64_t o) { return make_dec(dec_absd(dec_of(o))); }
int64_t jc_bigdec_plus(int64_t o) {
  JcBigDec *a = dec_of(o);
  return make_dec(dec_new(big_clone(a->u), a->scale));
}

static JcBigDec *dec_align_add(JcBigDec *a, JcBigDec *b, int subB) {
  int32_t scale = a->scale > b->scale ? a->scale : b->scale;
  JcBig *ad = big_mul_pow10(a->u, scale - a->scale);
  JcBig *bd = big_mul_pow10(b->u, scale - b->scale);
  if (subB) bd = big_neg(bd);
  return dec_new(big_add_signed(ad, bd), scale);
}

int64_t jc_bigdec_add(int64_t o, int64_t other) {
  return make_dec(dec_align_add(dec_of(o), dec_of(other), 0));
}
int64_t jc_bigdec_subtract(int64_t o, int64_t other) {
  return make_dec(dec_align_add(dec_of(o), dec_of(other), 1));
}
int64_t jc_bigdec_multiply(int64_t o, int64_t other) {
  JcBigDec *a = dec_of(o), *b = dec_of(other);
  return make_dec(dec_new(big_mul_signed(a->u, b->u), (int64_t)a->scale + b->scale));
}

static int inc_for_mode(int cmp, int qodd, int sign, int mode, int nonzero_rem) {
  switch (mode) {
    case 0: return nonzero_rem ? 1 : 0; /* UP */
    case 1: return 0;                   /* DOWN */
    case 2: return (sign > 0 && nonzero_rem) ? 1 : 0; /* CEILING */
    case 3: return (sign < 0 && nonzero_rem) ? 1 : 0; /* FLOOR */
    case 4: return cmp >= 0 ? 1 : 0;    /* HALF_UP */
    case 5: return cmp > 0 ? 1 : 0;     /* HALF_DOWN */
    case 6: return cmp > 0 ? 1 : (cmp == 0 && qodd) ? 1 : 0; /* HALF_EVEN */
    case 7:
      if (nonzero_rem) throw_arith("Rounding necessary");
      return 0;
  }
  return 0;
}

static int big_is_zero(const JcBig *b) { return b->n == 0; }
static int big_is_one(const JcBig *b) { return b->n == 1 && b->d[0] == 1; }
static int big_is_odd(const JcBig *b) { return b->n > 0 && (b->d[0] & 1u); }

static JcBig *big_add_mag_one(JcBig *a) {
  return big_add_mag(a, big_from_i64(1));
}

static JcBigDec *dec_round_mc(JcBigDec *d, int32_t precision, int mode) {
  if (precision <= 0) return dec_new(big_clone(d->u), d->scale);
  if (d->u->sign == 0) return dec_new(big_clone(d->u), d->scale);
  int n = big_digits10(d->u);
  if (n <= precision) return dec_new(big_clone(d->u), d->scale);
  int drop = n - precision;
  JcBig *p10 = big_pow10(drop);
  JcBig *absu = big_abs(d->u);
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(absu, p10, &q, &r);
  int cmp = 0;
  JcBig *r2 = big_add_mag(r, r);
  cmp = big_cmp_mag(r2, p10);
  int inc = inc_for_mode(cmp, big_is_odd(q), d->u->sign, mode, r->n != 0);
  if (inc) q = big_add_mag(q, big_from_i64(1));
  if (big_digits10(q) > precision) {
    uint32_t rem = 0;
    q = big_div_small(q, 10, &rem);
    drop++;
  }
  if (q->n) q->sign = d->u->sign;
  int64_t newscale = (int64_t)d->scale - drop;
  return dec_new(q, newscale);
}

static JcBigDec *round_dec_obj(JcBigDec *d, int64_t mc) {
  JcMathContext *m = mc_of(mc);
  return dec_round_mc(d, m->precision, m->mode);
}

int64_t jc_bigdec_add_mc(int64_t o, int64_t other, int64_t mc) {
  JcBigDec *x = dec_align_add(dec_of(o), dec_of(other), 0);
  return make_dec(round_dec_obj(x, mc));
}
int64_t jc_bigdec_subtract_mc(int64_t o, int64_t other, int64_t mc) {
  JcBigDec *x = dec_align_add(dec_of(o), dec_of(other), 1);
  return make_dec(round_dec_obj(x, mc));
}
int64_t jc_bigdec_multiply_mc(int64_t o, int64_t other, int64_t mc) {
  JcBigDec *a = dec_of(o), *b = dec_of(other);
  JcBigDec *x = dec_new(big_mul_signed(a->u, b->u), (int64_t)a->scale + b->scale);
  return make_dec(round_dec_obj(x, mc));
}
int64_t jc_bigdec_negate_mc(int64_t o, int64_t mc) {
  return make_dec(round_dec_obj(dec_neg(dec_of(o)), mc));
}
int64_t jc_bigdec_abs_mc(int64_t o, int64_t mc) {
  return make_dec(round_dec_obj(dec_absd(dec_of(o)), mc));
}
int64_t jc_bigdec_plus_mc(int64_t o, int64_t mc) {
  return make_dec(round_dec_obj(dec_of(o), mc));
}
int64_t jc_bigdec_round(int64_t o, int64_t mc) {
  return make_dec(round_dec_obj(dec_of(o), mc));
}

/* divide a/b rounding to targetScale */
static JcBigDec *dec_divide_scale(JcBigDec *a, JcBigDec *b, int64_t targetScale, int mode) {
  if (b->u->sign == 0) throw_arith("Division by zero");
  if (a->u->sign == 0) {
    return dec_new(big_zero_new(), targetScale);
  }
  int64_t shift = targetScale + (int64_t)b->scale - a->scale;
  JcBig *num = big_abs(a->u);
  JcBig *den = big_abs(b->u);
  if (shift > 0) num = big_mul_pow10(num, (int)shift);
  else if (shift < 0) den = big_mul_pow10(den, (int)(-shift));
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(num, den, &q, &r);
  int sign = a->u->sign * b->u->sign;
  JcBig *r2 = big_add_mag(r, r);
  int cmp = big_cmp_mag(r2, den);
  int inc = inc_for_mode(cmp, big_is_odd(q), sign, mode, r->n != 0);
  if (inc) q = big_add_mag(q, big_from_i64(1));
  if (q->n) q->sign = sign;
  return dec_new(q, targetScale);
}

static JcBigDec *dec_exact_divide(JcBigDec *a, JcBigDec *b, int *ok) {
  *ok = 1;
  if (b->u->sign == 0) throw_arith("Division by zero");
  int64_t preferred = (int64_t)a->scale - b->scale;
  if (a->u->sign == 0) return dec_new(big_zero_new(), preferred);
  JcBig *A = big_abs(a->u);
  JcBig *B = big_abs(b->u);
  JcBig *g = big_gcd_mag(A, B);
  JcBig *Ar = NULL, *Br0 = NULL, *Br = NULL, *rr = NULL;
  big_divmod_mag(A, g, &Ar, NULL);
  big_divmod_mag(B, g, &Br0, NULL);
  Br = Br0;
  int p2 = 0, p5 = 0;
  while (Br->n > 0 && (Br->d[0] & 1u) == 0) {
    Br = big_div_small(Br, 2, NULL);
    p2++;
  }
  while (Br->n > 0) {
    uint32_t rem = 0;
    JcBig *q = big_div_small(Br, 5, &rem);
    if (rem != 0) break;
    Br = q;
    p5++;
  }
  if (!big_is_one(Br)) { *ok = 0; return NULL; }
  int k = p2 > p5 ? p2 : p5;
  JcBig *num = big_mul_pow10(Ar, k);
  JcBig *Q = NULL;
  big_divmod_mag(num, Br0, &Q, &rr);
  if (Q->n) Q->sign = a->u->sign * b->u->sign;
  return dec_new(Q, k + preferred);
}

int64_t jc_bigdec_divide_exact(int64_t o, int64_t other) {
  JcBigDec *a = dec_of(o), *b = dec_of(other);
  int ok = 0;
  JcBigDec *r = dec_exact_divide(a, b, &ok);
  if (!ok) throw_arith("Non-terminating decimal expansion; no exact representable decimal result.");
  return make_dec(r);
}

int64_t jc_bigdec_divide(int64_t o, int64_t other, int32_t scale, int32_t mode) {
  return make_dec(dec_divide_scale(dec_of(o), dec_of(other), scale, mode));
}
int64_t jc_bigdec_divide_rm_scale(int64_t o, int64_t other, int32_t scale, int64_t rm) {
  return make_dec(dec_divide_scale(dec_of(o), dec_of(other), scale, mode_of_obj(rm)));
}
int64_t jc_bigdec_divide_rm(int64_t o, int64_t other, int64_t rm) {
  return make_dec(dec_divide_scale(dec_of(o), dec_of(other), dec_of(o)->scale, mode_of_obj(rm)));
}
int64_t jc_bigdec_divide_mode(int64_t o, int64_t other, int32_t mode) {
  return make_dec(dec_divide_scale(dec_of(o), dec_of(other), dec_of(o)->scale, mode));
}

static int64_t dec_adjusted_ratio(JcBigDec *a, JcBigDec *b) {
  JcBig *A = big_abs(a->u), *B = big_abs(b->u);
  int da = big_digits10(A), db = big_digits10(B);
  int64_t exp0 = (int64_t)(da - db) + (int64_t)b->scale - a->scale;
  int cmp;
  if (da >= db) {
    JcBig *Bp = big_mul_pow10(B, da - db);
    cmp = big_cmp_mag(A, Bp);
  } else {
    JcBig *Ap = big_mul_pow10(A, db - da);
    cmp = big_cmp_mag(Ap, B);
  }
  if (cmp < 0) exp0--;
  return exp0;
}

static JcBigDec *dec_divide_ctx(JcBigDec *a, JcBigDec *b, int32_t precision, int32_t mode) {
  if (b->u->sign == 0) throw_arith("Division by zero");
  if (precision <= 0) {
    int ok = 0;
    JcBigDec *r = dec_exact_divide(a, b, &ok);
    if (!ok) throw_arith("Non-terminating decimal expansion; no exact representable decimal result.");
    return r;
  }
  int ok = 0;
  JcBigDec *ex = dec_exact_divide(a, b, &ok);
  if (ok) {
    if (big_digits10(ex->u) <= precision) return ex;
    return dec_round_mc(ex, precision, mode);
  }
  int64_t adj = dec_adjusted_ratio(a, b);
  int64_t targetScale = (int64_t)precision - 1 - adj;
  return dec_divide_scale(a, b, targetScale, mode);
}

int64_t jc_bigdec_divide_mc(int64_t o, int64_t other, int64_t mc) {
  JcBigDec *a = dec_of(o), *b = dec_of(other);
  JcMathContext *m = mc_of(mc);
  return make_dec(dec_divide_ctx(a, b, m->precision, m->mode));
}

static JcBigDec *dec_div_int(JcBigDec *a, JcBigDec *b) {
  if (b->u->sign == 0) throw_arith("Division by zero");
  int64_t shift = (int64_t)b->scale - a->scale;
  JcBig *num = big_abs(a->u);
  JcBig *den = big_abs(b->u);
  if (shift > 0) num = big_mul_pow10(num, (int)shift);
  else if (shift < 0) den = big_mul_pow10(den, (int)(-shift));
  JcBig *q = NULL;
  big_divmod_mag(num, den, &q, NULL);
  int sign = a->u->sign * b->u->sign;
  if (q->n) q->sign = sign;
  int64_t pref = (int64_t)a->scale - b->scale;
  int64_t rs = pref > 0 ? pref : 0;
  JcBig *u = big_mul_pow10(q, (int)rs);
  if (u->n) u->sign = sign;
  return dec_new(u, rs);
}

int64_t jc_bigdec_divideToIntegralValue(int64_t o, int64_t other) {
  return make_dec(dec_div_int(dec_of(o), dec_of(other)));
}

int64_t jc_bigdec_divideToIntegralValue_mc(int64_t o, int64_t other, int64_t mc) {
  JcBigDec *q = dec_div_int(dec_of(o), dec_of(other));
  JcMathContext *m = mc_of(mc);
  if (m->precision > 0) {
    while (q->scale > 0 && big_digits10(q->u) > m->precision) {
      q = dec_new(big_div_small(q->u, 10, NULL), (int64_t)q->scale - 1);
    }
    if (big_digits10(q->u) > m->precision) throw_arith("Division impossible");
  }
  return make_dec(q);
}

static JcBigDec *dec_remainder_calc(JcBigDec *a, JcBigDec *b, JcBigDec *q) {
  JcBigDec *prod = dec_new(big_mul_signed(q->u, b->u), (int64_t)q->scale + b->scale);
  JcBigDec *negprod = dec_neg(prod);
  return dec_align_add(a, negprod, 0);
}

int64_t jc_bigdec_remainder(int64_t o, int64_t other) {
  JcBigDec *a = dec_of(o), *b = dec_of(other);
  JcBigDec *q = dec_div_int(a, b);
  return make_dec(dec_remainder_calc(a, b, q));
}
int64_t jc_bigdec_remainder_mc(int64_t o, int64_t other, int64_t mc) {
  JcBigDec *a = dec_of(o), *b = dec_of(other);
  JcBigDec *q = dec_div_int(a, b);
  JcMathContext *m = mc_of(mc);
  if (m->precision > 0) {
    while (q->scale > 0 && big_digits10(q->u) > m->precision) {
      q = dec_new(big_div_small(q->u, 10, NULL), (int64_t)q->scale - 1);
    }
    if (big_digits10(q->u) > m->precision) throw_arith("Division impossible");
  }
  return make_dec(dec_remainder_calc(a, b, q));
}

static int64_t dec_divrem_array(JcBigDec *a, JcBigDec *b, int64_t mc, int useMC) {
  JcBigDec *q, *r;
  if (useMC) {
    JcBigDec *qq = dec_div_int(a, b);
    JcMathContext *m = mc_of(mc);
    if (m->precision > 0) {
      while (qq->scale > 0 && big_digits10(qq->u) > m->precision) {
        qq = dec_new(big_div_small(qq->u, 10, NULL), (int64_t)qq->scale - 1);
      }
      if (big_digits10(qq->u) > m->precision) throw_arith("Division impossible");
    }
    q = qq;
  } else {
    q = dec_div_int(a, b);
  }
  r = dec_remainder_calc(a, b, q);
  jc_class *k = jc_class_for_name("[Ljava/math/BigDecimal;");
  jc_array *arr = (jc_array *)jc_newarray(k, 2, 8);
  jc_arr_store(arr, 0, make_dec(dec_new(big_clone(q->u), q->scale)), JC_EL_REF);
  jc_arr_store(arr, 1, make_dec(r), JC_EL_REF);
  return (int64_t)(intptr_t)arr;
}

int64_t jc_bigdec_divideAndRemainder(int64_t o, int64_t other) {
  return dec_divrem_array(dec_of(o), dec_of(other), 0, 0);
}
int64_t jc_bigdec_divideAndRemainder_mc(int64_t o, int64_t other, int64_t mc) {
  return dec_divrem_array(dec_of(o), dec_of(other), mc, 1);
}

int64_t jc_bigdec_pow(int64_t o, int32_t n) {
  if (n < 0 || n > 999999999) throw_arith("Invalid operation");
  JcBigDec *a = dec_of(o);
  if (n == 0) return make_dec_u(big_from_i64(1), 0);
  JcBig *u = big_pow_u32(a->u, (uint32_t)n);
  int64_t sc = (int64_t)a->scale * n;
  if (sc < INT32_MIN || sc > INT32_MAX) throw_arith("Invalid operation");
  return make_dec(dec_new(u, sc));
}

int64_t jc_bigdec_pow_mc(int64_t o, int32_t n, int64_t mc) {
  JcBigDec *a = dec_of(o);
  JcMathContext *m = mc_of(mc);
  if (m->precision == 0) return jc_bigdec_pow(o, n);
  if (n < -999999999 || n > 999999999) throw_arith("Invalid operation");
  if (n == 0) return make_dec_u(big_from_i64(1), 0);
  uint32_t mag = (uint32_t)(n < 0 ? -n : n);
  int elength = 1;
  for (uint32_t t = mag; t >= 10; t /= 10) elength++;
  if (elength > m->precision) throw_arith("Invalid operation");
  int32_t workp = m->precision + elength + 1;
  int32_t workmode = m->mode;
  JcBigDec *lhs = dec_new(big_clone(a->u), a->scale);
  JcBigDec *acc = dec_new(big_from_i64(1), 0);
  int seenbit = 0;
  for (int i = 1;; i++) {
    mag <<= 1;
    if ((mag & 0x80000000u) != 0) {
      seenbit = 1;
      acc = dec_new(big_mul_signed(acc->u, lhs->u), (int64_t)acc->scale + lhs->scale);
      acc = dec_round_mc(acc, workp, workmode);
    }
    if (i == 31) break;
    if (seenbit) {
      acc = dec_new(big_mul_signed(acc->u, acc->u), (int64_t)acc->scale + acc->scale);
      acc = dec_round_mc(acc, workp, workmode);
    }
  }
  if (n < 0) {
    JcBigDec *one = dec_new(big_from_i64(1), 0);
    acc = dec_divide_ctx(one, acc, workp, workmode);
  }
  acc = dec_round_mc(acc, m->precision, m->mode);
  return make_dec(acc);
}

static JcBigDec *dec_sqrt(JcBigDec *a, int64_t mco) {
  JcMathContext *m = mc_of(mco);
  if (a->u->sign < 0) throw_arith("Attempted square root of negative BigDecimal");
  if (a->u->sign == 0) {
    return dec_new(big_zero_new(), a->scale / 2);
  }
  int precision = m->precision;
  int mode = m->mode;
  /* Try an exact square root first. */
  int64_t rscale = a->scale / 2;
  int64_t shift = 2 * rscale - a->scale;
  JcBig *rad = big_clone(a->u);
  int haveRad = 1;
  if (shift >= 0) rad = big_mul_pow10(rad, (int)shift);
  else {
    uint32_t rem = 0;
    /* divide by 10^(-shift) */
    JcBig *p = big_pow10((int)(-shift));
    JcBig *qq = NULL, *rr = NULL;
    big_divmod_mag(big_abs(rad), p, &qq, &rr);
    if (rr->sign != 0) haveRad = 0;
    else rad = qq;
    (void)rem;
  }
  JcBig *root = NULL;
  if (haveRad) {
    root = big_isqrt(rad);
    JcBig *sq = big_mul_signed(root, root);
    if (big_cmp_mag(sq, rad) != 0) haveRad = 0;
  }
  if (haveRad) {
    JcBigDec *ex = dec_new(root, rscale);
    if (precision <= 0 && mode != 7) return ex; /* unlimited exact */
    if (mode == 7) {
      if (precision > 0 && big_digits10(ex->u) > precision) {
        /* rounding mode UNNECESSARY will throw if inexact; exact with fewer digits is fine */
        return dec_round_mc(ex, precision, mode);
      }
      return ex;
    }
    if (precision > 0 && big_digits10(ex->u) > precision)
      return dec_round_mc(ex, precision, mode);
    return ex;
  }
  if (precision <= 0) throw_arith("Computed square root not exact.");
  if (mode == 7) throw_arith("Computed square root not exact.");

  /* Approximate square root via integer sqrt with guard digits. */
  JcBig *absU = big_abs(a->u);
  int64_t adjusted_a = (int64_t)big_digits10(absU) - 1 - (int64_t)a->scale;
  int64_t adjusted_res = adjusted_a / 2;
  if (adjusted_a < 0 && (adjusted_a % 2) != 0) adjusted_res--;
  int64_t resultScale = (int64_t)precision - 1 - adjusted_res;
  int64_t minW = (a->scale >= 0) ? ((int64_t)a->scale + 1) / 2 : (int64_t)a->scale / 2;
  int64_t W = resultScale + 6;
  if (W < minW) W = minW;
  int64_t wshift = 2 * W - a->scale;
  JcBig *R = big_clone(absU);
  if (wshift >= 0) R = big_mul_pow10(R, (int)wshift);
  else {
    JcBig *p = big_pow10((int)(-wshift));
    JcBig *q = NULL, *rr = NULL;
    big_divmod_mag(big_abs(absU), p, &q, &rr);
    R = q;
  }
  JcBig *Q = big_isqrt(R);
  int64_t drop = W - resultScale;
  JcBig *div = big_pow10((int)drop);
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(Q, div, &q, &r);
  /* compare r+frac with div/2 using Q^2 vs R for frac>0 */
  JcBig *r2 = big_add_mag(r, r);
  int cmp = big_cmp_mag(r2, div);
  int fracNonzero = 1;
  JcBig *sq = big_mul_signed(Q, Q);
  if (big_cmp_mag(sq, R) == 0) fracNonzero = 0;
  if (cmp == 0 && fracNonzero) cmp = 1;
  int nonzero_rem = (r->sign != 0) || fracNonzero;
  /* positive value sign=1 */
  int inc = inc_for_mode(cmp, big_is_odd(q), 1, mode, nonzero_rem);
  if (inc) q = big_add_mag(q, big_from_i64(1));
  if (big_digits10(q) > precision) {
    q = big_div_small(q, 10, NULL);
    resultScale--;
  }
  /* JDK drops trailing zeros in non-exact sqrt results. */
  while (resultScale > INT32_MIN) {
    uint32_t rem = 0;
    if (q->n == 0) break;
    if ((q->d[0] % 10) != 0) break;
    JcBig *q2 = big_div_small(q, 10, &rem);
    if (rem != 0) break;
    q = q2;
    resultScale--;
  }
  return dec_new(q, resultScale);
}

int64_t jc_bigdec_sqrt(int64_t o, int64_t mc) {
  return make_dec(dec_sqrt(dec_of(o), mc));
}

int64_t jc_bigdec_setScale(int64_t o, int32_t targetScale) {
  JcBigDec *a = dec_of(o);
  if (a->u->sign == 0) return make_dec(dec_new(big_zero_new(), targetScale));
  int64_t diff = (int64_t)targetScale - a->scale;
  if (diff >= 0) {
    return make_dec(dec_new(big_mul_pow10(a->u, (int)diff), targetScale));
  }
  JcBig *p10 = big_pow10((int)(-diff));
  JcBig *absu = big_abs(a->u);
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(absu, p10, &q, &r);
  int nonzero = r->n != 0;
  int mode = 7; /* UNNECESSARY */
  (void)mode;
  if (nonzero) throw_arith("Rounding necessary");
  if (q->n) q->sign = a->u->sign;
  return make_dec(dec_new(q, targetScale));
}

int64_t jc_bigdec_setScale_mode(int64_t o, int32_t targetScale, int32_t mode) {
  JcBigDec *a = dec_of(o);
  int64_t diff = (int64_t)targetScale - a->scale;
  if (diff >= 0) {
    if (a->u->sign == 0) return make_dec(dec_new(big_zero_new(), targetScale));
    return make_dec(dec_new(big_mul_pow10(a->u, (int)diff), targetScale));
  }
  if (a->u->sign == 0) return make_dec(dec_new(big_zero_new(), targetScale));
  JcBig *p10 = big_pow10((int)(-diff));
  JcBig *absu = big_abs(a->u);
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(absu, p10, &q, &r);
  JcBig *r2 = big_add_mag(r, r);
  int cmp = big_cmp_mag(r2, p10);
  int inc = inc_for_mode(cmp, big_is_odd(q), a->u->sign, mode, r->n != 0);
  if (inc) q = big_add_mag(q, big_from_i64(1));
  if (q->n) q->sign = a->u->sign;
  return make_dec(dec_new(q, targetScale));
}

int64_t jc_bigdec_setScale_rm(int64_t o, int32_t targetScale, int64_t rm) {
  return jc_bigdec_setScale_mode(o, targetScale, mode_of_obj(rm));
}

int64_t jc_bigdec_movePointLeft(int64_t o, int32_t n) {
  JcBigDec *a = dec_of(o);
  return make_dec(dec_new(big_clone(a->u), (int64_t)a->scale + n));
}
int64_t jc_bigdec_movePointRight(int64_t o, int32_t n) {
  JcBigDec *a = dec_of(o);
  int64_t ns = (int64_t)a->scale - n;
  if (ns >= 0) return make_dec(dec_new(big_clone(a->u), ns));
  if (a->u->sign == 0) return make_dec(dec_new(big_zero_new(), 0));
  return make_dec(dec_new(big_mul_pow10(a->u, (int)(-ns)), 0));
}
int64_t jc_bigdec_scaleByPowerOfTen(int64_t o, int32_t n) {
  JcBigDec *a = dec_of(o);
  return make_dec(dec_new(big_clone(a->u), (int64_t)a->scale - n));
}

int64_t jc_bigdec_stripTrailingZeros(int64_t o) {
  JcBigDec *a = dec_of(o);
  if (a->u->sign == 0) return make_dec(dec_new(big_zero_new(), 0));
  JcBig *u = big_clone(a->u);
  int64_t sc = a->scale;
  while (u->n > 0) {
    uint32_t rem = 0;
    JcBig *q = big_div_small(u, 10, &rem);
    if (rem != 0) break;
    u = q;
    sc--;
  }
  return make_dec(dec_new(u, sc));
}

int64_t jc_bigdec_toBigInteger(int64_t o) {
  JcBigDec *d = dec_of(o);
  if (d->u->sign == 0) return make_big(big_zero_new());
  if (d->scale <= 0) {
    JcBig *u = big_mul_pow10(d->u, -d->scale);
    return make_big(u);
  }
  JcBig *p10 = big_pow10(d->scale);
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(big_abs(d->u), p10, &q, &r);
  if (q->n) q->sign = d->u->sign;
  return make_big(q);
}

int64_t jc_bigdec_toBigIntegerExact(int64_t o) {
  JcBigDec *d = dec_of(o);
  if (d->u->sign == 0) return make_big(big_zero_new());
  if (d->scale <= 0) return make_big(big_mul_pow10(d->u, -d->scale));
  JcBig *p10 = big_pow10(d->scale);
  JcBig *q = NULL, *r = NULL;
  big_divmod_mag(big_abs(d->u), p10, &q, &r);
  if (r->sign != 0) throw_arith("Rounding necessary");
  if (q->n) q->sign = d->u->sign;
  return make_big(q);
}

static int64_t dec_to_double_bits(JcBigDec *d) {
  int64_t sv = 0;
  /* Build a temporary object? Avoid: call toString through local helper. */
  JcBig *u = d->u;
  char *digits = big_to_cstr(u);
  int neg = digits[0] == '-';
  const char *dg = neg ? digits + 1 : digits;
  int len = (int)strlen(dg);
  int64_t adj = (int64_t)len - 1 - (int64_t)d->scale;
  char buf[1024];
  int p = 0;
  if (neg) buf[p++] = '-';
  buf[p++] = dg[0];
  if (len > 1) {
    buf[p++] = '.';
    for (int i = 1; i < len && p < 900; i++) buf[p++] = dg[i];
  }
  p += snprintf(buf + p, sizeof buf - (size_t)p, "e%lld", (long long)adj);
  double v = strtod(buf, NULL);
  int64_t bits = 0;
  memcpy(&bits, &v, 8);
  return bits;
}

int64_t jc_bigdec_doubleValue(int64_t o) { return dec_to_double_bits(dec_of(o)); }
int64_t jc_bigdec_double(int64_t o) { return dec_to_double_bits(dec_of(o)); }
int64_t jc_bigdec_floatValue(int64_t o) {
  double dv;
  int64_t bits = dec_to_double_bits(dec_of(o));
  memcpy(&dv, &bits, 8);
  float f = (float)dv;
  uint32_t u = 0;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}
int64_t jc_bigdec_intValue(int64_t o) { return jc_bigint_intValue(jc_bigdec_toBigInteger(o)); }
int64_t jc_bigdec_longValue(int64_t o) { return jc_bigint_longValue(jc_bigdec_toBigInteger(o)); }
int32_t jc_bigdec_shortValue(int64_t o) { return (int16_t)jc_bigdec_intValue(o); }
int32_t jc_bigdec_byteValue(int64_t o) { return (int8_t)jc_bigdec_intValue(o); }

int32_t jc_bigdec_intValueExact(int64_t o) {
  return jc_bigint_intValueExact(jc_bigdec_toBigIntegerExact(o));
}
int64_t jc_bigdec_longValueExact(int64_t o) {
  return jc_bigint_longValueExact(jc_bigdec_toBigIntegerExact(o));
}
int32_t jc_bigdec_shortValueExact(int64_t o) {
  return jc_bigint_shortValueExact(jc_bigdec_toBigIntegerExact(o));
}
int32_t jc_bigdec_byteValueExact(int64_t o) {
  return jc_bigint_byteValueExact(jc_bigdec_toBigIntegerExact(o));
}

int64_t jc_bigdec_valueOf(long long v) { return make_dec(dec_from_i64((int64_t)v)); }
int64_t jc_bigdec_valueOf_scale(int64_t v, int32_t scale) { return make_dec(dec_new(big_from_i64(v), scale)); }

int64_t jc_bigdec_valueOf_double(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  if (isnan(d) || isinf(d)) throw_nfe("Infinite or NaN");
  int64_t s = jc_double_to_string(bits);
  jc_string *str = (jc_string *)(intptr_t)s;
  return make_dec(dec_parse_string(str));
}

int64_t jc_bigdec_min(int64_t a, int64_t b) { return jc_bigdec_compareTo(a, b) <= 0 ? a : b; }
int64_t jc_bigdec_max(int64_t a, int64_t b) { return jc_bigdec_compareTo(a, b) >= 0 ? a : b; }

/* runtime compatibility aliases */
int64_t jc_big_to_string_of(int64_t o) { return jc_bigint_toString(o); }
int64_t jc_bigdec_to_string_of(int64_t o) { return jc_bigdec_toString(o); }
int64_t jc_bigdec_double_of(int64_t o) { return jc_bigdec_doubleValue(o); }

/* ========================================================= MathContext */

static const char *rm_names[8] = {
  "UP", "DOWN", "CEILING", "FLOOR", "HALF_UP", "HALF_DOWN", "HALF_EVEN", "UNNECESSARY"
};

int64_t jc_roundingmode_of(int32_t mode) {
  if (mode < 0 || mode > 7) mode = 4;
  if (!g_rm_const[mode]) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/RoundingMode"));
    const char *name = rm_names[mode];
    jc_enum_init((int64_t)(intptr_t)o, jc_string_from_utf8(name, (int32_t)strlen(name)), mode);
    g_rm_const[mode] = (int64_t)(intptr_t)o;
  }
  return g_rm_const[mode];
}

int64_t jc_roundingmode_valueOf(int64_t s) {
  if (s == 0) throw_npe("null name");
  jc_string *str = (jc_string *)(intptr_t)s;
  char buf[32];
  if (str->length <= 0 || str->length >= 31) throw_iae("No enum constant");
  for (int i = 0; i < str->length; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[str->length] = 0;
  for (int i = 0; i < 8; i++) {
    if (strcmp(buf, rm_names[i]) == 0) return jc_roundingmode_of(i);
  }
  char msg[96];
  snprintf(msg, sizeof msg, "No enum constant java.math.RoundingMode.%s", buf);
  throw_iae(msg);
  return 0;
}

int64_t jc_roundingmode_values(void) {
  jc_class *k = jc_class_for_name("[Ljava/math/RoundingMode;");
  jc_array *arr = (jc_array *)jc_newarray(k, 8, 8);
  for (int i = 0; i < 8; i++) jc_arr_store(arr, i, jc_roundingmode_of(i), JC_EL_REF);
  return (int64_t)(intptr_t)arr;
}

int64_t jc_roundingmode_name(int64_t o) {
  int mode = mode_of_obj(o);
  const char *n = rm_names[mode & 7];
  return jc_string_from_utf8(n, (int32_t)strlen(n));
}
int64_t jc_roundingmode_toString(int64_t o) { return jc_roundingmode_name(o); }
int32_t jc_roundingmode_ordinal(int64_t o) { return mode_of_obj(o); }

static JcMathContext *mc_new(int32_t precision, int32_t mode) {
  JcMathContext *m = (JcMathContext *)GC_MALLOC(sizeof(JcMathContext));
  m->precision = precision;
  m->mode = mode;
  return m;
}

void jc_mathcontext_init_int(int64_t self, int32_t precision) {
  if (self == 0) throw_npe("null MathContext");
  if (precision < 0) throw_iae("Digits < 0");
  *(void **)((char *)(intptr_t)self + 8) = mc_new(precision, 4);
}

void jc_mathcontext_init_rm(int64_t self, int32_t precision, int64_t rm) {
  if (self == 0) throw_npe("null MathContext");
  if (precision < 0) throw_iae("Digits < 0");
  int mode = mode_of_obj(rm);
  *(void **)((char *)(intptr_t)self + 8) = mc_new(precision, mode);
}

void jc_mathcontext_init_str(int64_t self, int64_t sv) {
  if (self == 0) throw_npe("null MathContext");
  if (sv == 0) throw_npe("null string");
  jc_string *s = (jc_string *)(intptr_t)sv;
  char buf[128];
  if (s->length <= 0 || s->length >= 120) throw_iae("bad string format");
  for (int i = 0; i < s->length; i++) buf[i] = (char)(s->chars[i] < 128 ? s->chars[i] : '?');
  buf[s->length] = 0;
  char *p = buf;
  if (strncmp(p, "precision=", 10) != 0) throw_iae("bad string format");
  p += 10;
  char *end = p;
  int64_t precision = 0;
  if (*p == '-') {
    /* let parse fail as digits<0 later */
    end = p + 1;
    while (*end >= '0' && *end <= '9') end++;
  } else {
    while (*end >= '0' && *end <= '9') end++;
  }
  if (end == p) throw_iae("bad string format");
  char save = *end;
  *end = 0;
  char *ep = NULL;
  long long pv = strtoll(p, &ep, 10);
  *end = save;
  if (pv < 0) throw_iae("Digits < 0");
  precision = pv;
  if (*end != ' ') throw_iae("bad string format");
  p = end + 1;
  if (strncmp(p, "roundingMode=", 13) != 0) throw_iae("bad string format");
  p += 13;
  int mode = -1;
  for (int i = 0; i < 8; i++) {
    if (strcmp(p, rm_names[i]) == 0) { mode = i; break; }
  }
  if (mode < 0) throw_iae("bad string format");
  *(void **)((char *)(intptr_t)self + 8) = mc_new((int32_t)precision, mode);
}

int64_t jc_mathcontext_const(int32_t which) {
  if (which < 0 || which > 3) which = 3;
  if (!g_mc_const[which]) {
    int32_t prec = which == 0 ? 7 : which == 1 ? 16 : which == 2 ? 34 : 0;
    int32_t mode = which == 3 ? 4 : 6;
    g_mc_const[which] = make_mc(mc_new(prec, mode));
  }
  return g_mc_const[which];
}

int32_t jc_mathcontext_getPrecision(int64_t o) { return mc_of(o)->precision; }
int64_t jc_mathcontext_getRoundingMode(int64_t o) { return jc_roundingmode_of(mc_of(o)->mode); }

int32_t jc_mathcontext_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_object *x = (jc_object *)(intptr_t)o;
  jc_object *y = (jc_object *)(intptr_t)other;
  if (!x->klass || !y->klass || strcmp(x->klass->name, "java/math/MathContext") != 0 ||
      strcmp(y->klass->name, "java/math/MathContext") != 0) return 0;
  JcMathContext *a = mc_of(o), *b = mc_of(other);
  return a->precision == b->precision && a->mode == b->mode;
}
int32_t jc_mathcontext_hashCode(int64_t o) {
  JcMathContext *m = mc_of(o);
  return 31 * m->precision + m->mode;
}
int64_t jc_mathcontext_toString(int64_t o) {
  JcMathContext *m = mc_of(o);
  char buf[96];
  int n = snprintf(buf, sizeof buf, "precision=%d roundingMode=%s", m->precision, rm_names[m->mode & 7]);
  return jc_string_from_utf8(buf, n);
}

int64_t jc_sb_to_string_of(int64_t o) { return jc_sb_to_string(o); }
int64_t jc_writer_to_string_of(int64_t o) { return jc_writer_to_string(o); }
