/* java.util.random / jdk.random provider algorithms and factory support.
   Algorithms match OpenJDK 21 jdk.random implementations bit-for-bit. */
/* Java has strict floating-point semantics; do not contract a*b+c into FMA,
   which changes results by 1-2 ulp on targets such as arm64 macOS. */
#pragma clang fp contract(off)
#include "jc.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern int64_t jc_rg_nextLong_raw(int64_t self);
extern double jc_randomzig_exp(int64_t self);
extern double jc_randomzig_gaussian(int64_t self);
extern int64_t jc_stream_limit(int64_t o, int64_t n);
extern int64_t jc_intstream_generate(int64_t supplier);
extern int64_t jc_longstream_generate(int64_t supplier);
extern int64_t jc_doublestream_generate(int64_t supplier);
extern int64_t jc_stream_of_array(int64_t arr);
extern void jc_bigint_init(int64_t self, int64_t strval);

enum {
  RG_L32X64 = 0,
  RG_L64X128,
  RG_L64X128SS,
  RG_L64X256,
  RG_L64X1024,
  RG_L128X128,
  RG_L128X256,
  RG_L128X1024,
  RG_XOROSHIRO,
  RG_XOSHIRO,
  RG_ALG_COUNT,
  RG_NONE = -1
};

static const char *rg_class_names[RG_ALG_COUNT] = {
  "jdk/random/L32X64MixRandom",
  "jdk/random/L64X128MixRandom",
  "jdk/random/L64X128StarStarRandom",
  "jdk/random/L64X256MixRandom",
  "jdk/random/L64X1024MixRandom",
  "jdk/random/L128X128MixRandom",
  "jdk/random/L128X256MixRandom",
  "jdk/random/L128X1024MixRandom",
  "jdk/random/Xoroshiro128PlusPlus",
  "jdk/random/Xoshiro256PlusPlus",
};

static const char *rg_names[RG_ALG_COUNT] = {
  "L32X64MixRandom", "L64X128MixRandom", "L64X128StarStarRandom",
  "L64X256MixRandom", "L64X1024MixRandom", "L128X128MixRandom",
  "L128X256MixRandom", "L128X1024MixRandom", "Xoroshiro128PlusPlus",
  "Xoshiro256PlusPlus",
};

static const char *rg_groups[RG_ALG_COUNT] = {
  "LXM", "LXM", "LXM", "LXM", "LXM", "LXM", "LXM", "LXM",
  "Xoroshiro", "Xoshiro",
};
static const int32_t rg_state_bits[RG_ALG_COUNT] = {
  96, 192, 192, 320, 1088, 256, 384, 1152, 128, 256
};
static const int32_t rg_equidistribution[RG_ALG_COUNT] = {
  1, 2, 2, 4, 16, 1, 1, 1, 1, 3
};
static const char *rg_periods[RG_ALG_COUNT] = {
  "79228162514264337589248983040",
  "6277101735386680763835789423207666416083908700390324961280",
  "6277101735386680763835789423207666416083908700390324961280",
  "2135987035920910082395021706169552114602704522356652769947041607822219725780622103278888377384960",
  "3316158518186977171087283760642741158699936149735704467159471849921418683482035763477878926564345847729145083728966646356210626353328840324989147544629059746554141479347263264595425816446455256534872353644097455203319930608430165174159005378955830171087831965898486080345430665055936553487340789901656166618015036886002108989440",
  "115792089237316195423570985008687907852929702298719625575994209400481361428480",
  "39402006196394479212279040100143613805079739270465446667948293404245721771496870329047345316421452266199196222095360",
  "61172327492847069472032393719205726809135813743440799050195397570919697796091958321786863938157971792315844506873509046544459008355036150650333616890210625686064472971480622053109783197015954399612052812141827922088117778074833698589048132156300022844899841969874763871624802603515651998113045708569927237462205950801913604801214743801985278935040",
  "340282366920938463463374607431768211455",
  "115792089237316195423570985008687907853269984665640564039457584007913129639935",
};

#define GOLDEN32 0x9e3779b9U
#define SILVER32 0x6a09e667U
#define GOLDEN64 0x9e3779b97f4a7c15ULL
#define SILVER64 0x6a09e667f3bcc909ULL

static uint32_t rg_mix_murmur32(uint32_t z) {
  z = (z ^ (z >> 16)) * 0x85ebca6bU;
  z = (z ^ (z >> 13)) * 0xc2b2ae35U;
  return z ^ (z >> 16);
}
static uint32_t rg_mix_lea32(uint32_t z) {
  z = (z ^ (z >> 16)) * 0xd36d884bU;
  z = (z ^ (z >> 16)) * 0xd36d884bU;
  return z ^ (z >> 16);
}
static uint64_t rg_mix_murmur64(uint64_t z) {
  z = (z ^ (z >> 33)) * 0xff51afd7ed558ccdULL;
  z = (z ^ (z >> 33)) * 0xc4ceb9fe1a85ec53ULL;
  return z ^ (z >> 33);
}
static uint64_t rg_mix_stafford13(uint64_t z) {
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
static uint64_t rg_mix_lea64(uint64_t z) {
  z = (z ^ (z >> 32)) * 0xdaba0b6eb09322e3ULL;
  z = (z ^ (z >> 32)) * 0xdaba0b6eb09322e3ULL;
  return z ^ (z >> 32);
}
static uint32_t rg_rotl32(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }
static uint64_t rg_rotl64(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
static uint64_t rg_umul_high(uint64_t a, uint64_t b) {
  uint64_t a0 = (uint32_t)a, a1 = a >> 32;
  uint64_t b0 = (uint32_t)b, b1 = b >> 32;
  uint64_t p00 = a0 * b0;
  uint64_t p01 = a0 * b1;
  uint64_t p10 = a1 * b0;
  uint64_t p11 = a1 * b1;
  uint64_t mid = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
  return p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}

static uint64_t *rg_slots(int64_t o) {
  if (o == 0) jc_throw_null();
  return (uint64_t *)((char *)(intptr_t)o + 8);
}

static int rg_alg_of(int64_t o) {
  if (o == 0) return RG_NONE;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return RG_NONE;
  for (int i = 0; i < RG_ALG_COUNT; i++) {
    if (strcmp(k->name, rg_class_names[i]) == 0) return i;
  }
  return RG_NONE;
}

static int64_t rg_alloc_class(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), name);
    return 0;
  }
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void rg_throw_iae(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
}

/* ---- constructors ---- */

static void init_l32(int64_t o, uint32_t a, uint32_t s, uint32_t x0, uint32_t x1) {
  uint64_t *p = rg_slots(o);
  p[0] = a | 1U;
  p[1] = s;
  if ((x0 | x1) == 0) {
    uint32_t v = s + GOLDEN32;
    x0 = rg_mix_murmur32(v);
    v += GOLDEN32;
    x1 = rg_mix_murmur32(v);
  }
  p[2] = x0;
  p[3] = x1;
}

static void init_l64x128(int64_t o, uint64_t a, uint64_t s, uint64_t x0, uint64_t x1) {
  uint64_t *p = rg_slots(o);
  p[0] = a | 1ULL;
  p[1] = s;
  if ((x0 | x1) == 0) {
    uint64_t v = s + GOLDEN64;
    x0 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x1 = rg_mix_stafford13(v);
  }
  p[2] = x0;
  p[3] = x1;
}

static void init_l64x256(int64_t o, uint64_t a, uint64_t s,
                         uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3) {
  uint64_t *p = rg_slots(o);
  p[0] = a | 1ULL;
  p[1] = s;
  if ((x0 | x1 | x2 | x3) == 0) {
    uint64_t v = s + GOLDEN64;
    x0 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x1 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x2 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x3 = rg_mix_stafford13(v);
  }
  p[2] = x0; p[3] = x1; p[4] = x2; p[5] = x3;
}

static void init_l64x1024(int64_t o, uint64_t a, uint64_t s, const uint64_t *x) {
  uint64_t *p = rg_slots(o);
  p[0] = a | 1ULL;
  p[1] = s;
  int allzero = 1;
  for (int i = 0; i < 16; i++) if (x[i] != 0) allzero = 0;
  p[2] = 15;
  if (allzero) {
    uint64_t v = s;
    for (int i = 0; i < 16; i++) {
      v += GOLDEN64;
      p[3 + i] = rg_mix_stafford13(v);
    }
  } else {
    for (int i = 0; i < 16; i++) p[3 + i] = x[i];
  }
}

static void init_l128x128(int64_t o, uint64_t ah, uint64_t al, uint64_t sh, uint64_t sl,
                          uint64_t x0, uint64_t x1) {
  uint64_t *p = rg_slots(o);
  p[0] = ah;
  p[1] = al | 1ULL;
  p[2] = sh;
  p[3] = sl;
  if ((x0 | x1) == 0) {
    uint64_t v = sh + GOLDEN64;
    x0 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x1 = rg_mix_stafford13(v);
  }
  p[4] = x0; p[5] = x1;
}

static void init_l128x256(int64_t o, uint64_t ah, uint64_t al, uint64_t sh, uint64_t sl,
                          uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3) {
  uint64_t *p = rg_slots(o);
  p[0] = ah;
  p[1] = al | 1ULL;
  p[2] = sh;
  p[3] = sl;
  if ((x0 | x1 | x2 | x3) == 0) {
    uint64_t v = sh + GOLDEN64;
    x0 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x1 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x2 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x3 = rg_mix_stafford13(v);
  }
  p[4] = x0; p[5] = x1; p[6] = x2; p[7] = x3;
}

static void init_l128x1024(int64_t o, uint64_t ah, uint64_t al, uint64_t sh, uint64_t sl,
                           const uint64_t *x) {
  uint64_t *p = rg_slots(o);
  p[0] = ah;
  p[1] = al | 1ULL;
  p[2] = sh;
  p[3] = sl;
  int allzero = 1;
  for (int i = 0; i < 16; i++) if (x[i] != 0) allzero = 0;
  p[4] = 15;
  if (allzero) {
    uint64_t v = sh;
    for (int i = 0; i < 16; i++) {
      v += GOLDEN64;
      p[5 + i] = rg_mix_stafford13(v);
    }
  } else {
    for (int i = 0; i < 16; i++) p[5 + i] = x[i];
  }
}

static void init_xoroshiro(int64_t o, uint64_t x0, uint64_t x1) {
  uint64_t *p = rg_slots(o);
  if ((x0 | x1) == 0) {
    x0 = GOLDEN64;
    x1 = SILVER64;
  }
  p[0] = x0; p[1] = x1;
}

static void init_xoshiro(int64_t o, uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3) {
  uint64_t *p = rg_slots(o);
  if ((x0 | x1 | x2 | x3) == 0) {
    uint64_t v = GOLDEN64;
    x0 = rg_mix_stafford13(v);
    v += GOLDEN64;
    x1 = v;
    v += GOLDEN64;
    x2 = v;
    v += GOLDEN64;
    x3 = v;
  }
  p[0] = x0; p[1] = x1; p[2] = x2; p[3] = x3;
}

static uint64_t rg_default_next(void) {
  static uint64_t counter = 0;
  if (counter == 0) {
    uint64_t seed = rg_mix_stafford13((uint64_t)time(NULL) * 1000ULL +
                                      (uint64_t)(uintptr_t)&counter);
    counter = seed == 0 ? GOLDEN64 : seed;
  }
  return __atomic_fetch_add(&counter, GOLDEN64, __ATOMIC_RELAXED);
}

static void rg_init_seed_alg(int64_t o, int alg, uint64_t seed) {
  switch (alg) {
    case RG_L32X64: {
      uint64_t t = seed ^ SILVER64;
      uint32_t a = rg_mix_murmur32((uint32_t)(t >> 32));
      uint32_t s = 1;
      uint32_t x0 = rg_mix_lea32((uint32_t)t);
      uint32_t x1 = rg_mix_lea32((uint32_t)t + GOLDEN32);
      init_l32(o, a, s, x0, x1);
      break;
    }
    case RG_L64X128:
    case RG_L64X128SS: {
      uint64_t t = seed ^ SILVER64;
      uint64_t a = rg_mix_murmur64(t);
      init_l64x128(o, a, 1, rg_mix_stafford13(t), rg_mix_stafford13(t + GOLDEN64));
      break;
    }
    case RG_L64X256: {
      uint64_t t = seed ^ SILVER64;
      uint64_t a = rg_mix_murmur64(t);
      init_l64x256(o, a, 1, rg_mix_stafford13(t), rg_mix_stafford13(t + GOLDEN64),
                   rg_mix_stafford13(t + 2 * GOLDEN64), rg_mix_stafford13(t + 3 * GOLDEN64));
      break;
    }
    case RG_L64X1024: {
      uint64_t t = seed ^ SILVER64;
      uint64_t a = rg_mix_murmur64(t);
      uint64_t x[16];
      for (int i = 0; i < 16; i++) x[i] = rg_mix_stafford13(t + (uint64_t)i * GOLDEN64);
      init_l64x1024(o, a, 1, x);
      break;
    }
    case RG_L128X128: {
      uint64_t t = seed ^ SILVER64;
      uint64_t ah = rg_mix_murmur64(t);
      uint64_t al = rg_mix_murmur64(t + GOLDEN64);
      uint64_t base = t + GOLDEN64;
      init_l128x128(o, ah, al, 0, 1, rg_mix_stafford13(base),
                    rg_mix_stafford13(base + GOLDEN64));
      break;
    }
    case RG_L128X256: {
      uint64_t t = seed ^ SILVER64;
      uint64_t ah = rg_mix_murmur64(t);
      uint64_t al = rg_mix_murmur64(t + GOLDEN64);
      uint64_t base = t + GOLDEN64;
      init_l128x256(o, ah, al, 0, 1,
                    rg_mix_stafford13(base),
                    rg_mix_stafford13(base + GOLDEN64),
                    rg_mix_stafford13(base + 2 * GOLDEN64),
                    rg_mix_stafford13(base + 3 * GOLDEN64));
      break;
    }
    case RG_L128X1024: {
      uint64_t t = seed ^ SILVER64;
      uint64_t ah = rg_mix_murmur64(t);
      uint64_t al = rg_mix_murmur64(t + GOLDEN64);
      uint64_t base = t + GOLDEN64;
      uint64_t x[16];
      for (int i = 0; i < 16; i++) x[i] = rg_mix_stafford13(base + (uint64_t)i * GOLDEN64);
      init_l128x1024(o, ah, al, 0, 1, x);
      break;
    }
    case RG_XOROSHIRO: {
      uint64_t t = seed ^ SILVER64;
      init_xoroshiro(o, rg_mix_stafford13(t), rg_mix_stafford13(t + GOLDEN64));
      break;
    }
    case RG_XOSHIRO: {
      uint64_t t = seed ^ SILVER64;
      init_xoshiro(o, rg_mix_stafford13(t),
                   rg_mix_stafford13(t + GOLDEN64),
                   rg_mix_stafford13(t + 2 * GOLDEN64),
                   rg_mix_stafford13(t + 3 * GOLDEN64));
      break;
    }
  }
}

static int32_t rg_seed_len(int64_t arr) {
  if (arr == 0) jc_throw_null();
  return ((jc_array *)(intptr_t)arr)->length;
}
static uint8_t rg_seed_byte(int64_t arr, int32_t i) {
  jc_array *a = (jc_array *)(intptr_t)arr;
  uint8_t *data = (uint8_t *)a->data;
  return data[i];
}

static void rg_convert_longs(int64_t arr, int n, int z, uint64_t *result) {
  int32_t len = rg_seed_len(arr);
  int m = len < (n << 3) ? len : (n << 3);
  memset(result, 0, sizeof(uint64_t) * (size_t)n);
  for (int j = 0; j < m; j++) result[j >> 3] = (result[j >> 3] << 8) | (uint64_t)rg_seed_byte(arr, j);
  uint64_t v = result[0];
  for (int j = (m + 7) >> 3; j < n; j++) {
    v += SILVER64;
    result[j] = rg_mix_murmur64(v);
  }
  int any = 0;
  for (int j = n - z; j < n; j++) if (result[j] != 0) any = 1;
  if (!any) {
    uint64_t w = result[0] & ~1ULL;
    for (int j = n - z; j < n; j++) {
      w += SILVER64;
      result[j] = rg_mix_murmur64(w);
    }
  }
}

static void rg_convert_ints(int64_t arr, int n, int z, uint32_t *result) {
  int32_t len = rg_seed_len(arr);
  int m = len < (n << 2) ? len : (n << 2);
  memset(result, 0, sizeof(uint32_t) * (size_t)n);
  for (int j = 0; j < m; j++) result[j >> 2] = (result[j >> 2] << 8) | (uint32_t)rg_seed_byte(arr, j);
  uint32_t v = result[0];
  for (int j = (m + 3) >> 2; j < n; j++) {
    v += SILVER32;
    result[j] = rg_mix_murmur32(v);
  }
  int any = 0;
  for (int j = n - z; j < n; j++) if (result[j] != 0) any = 1;
  if (!any) {
    uint32_t w = result[0] & ~1U;
    for (int j = n - z; j < n; j++) {
      w += SILVER32;
      result[j] = rg_mix_murmur32(w);
    }
  }
}

static void rg_init_bytes_alg(int64_t o, int alg, int64_t arr) {
  uint64_t d64[20];
  uint32_t d32[4];
  switch (alg) {
    case RG_L32X64:
      rg_convert_ints(arr, 4, 2, d32);
      init_l32(o, d32[0], d32[1], d32[2], d32[3]);
      break;
    case RG_L64X128:
    case RG_L64X128SS:
      rg_convert_longs(arr, 4, 2, d64);
      init_l64x128(o, d64[0], d64[1], d64[2], d64[3]);
      break;
    case RG_L64X256:
      rg_convert_longs(arr, 6, 4, d64);
      init_l64x256(o, d64[0], d64[1], d64[2], d64[3], d64[4], d64[5]);
      break;
    case RG_L64X1024:
      rg_convert_longs(arr, 18, 16, d64);
      init_l64x1024(o, d64[0], d64[1], d64 + 2);
      break;
    case RG_L128X128:
      rg_convert_longs(arr, 6, 2, d64);
      init_l128x128(o, d64[0], d64[1], d64[2], d64[3], d64[4], d64[5]);
      break;
    case RG_L128X256:
      rg_convert_longs(arr, 8, 4, d64);
      init_l128x256(o, d64[0], d64[1], d64[2], d64[3], d64[4], d64[5], d64[6], d64[7]);
      break;
    case RG_L128X1024:
      rg_convert_longs(arr, 20, 16, d64);
      init_l128x1024(o, d64[0], d64[1], d64[2], d64[3], d64 + 4);
      break;
    case RG_XOROSHIRO:
      rg_convert_longs(arr, 2, 2, d64);
      init_xoroshiro(o, d64[0], d64[1]);
      break;
    case RG_XOSHIRO:
      rg_convert_longs(arr, 4, 4, d64);
      init_xoshiro(o, d64[0], d64[1], d64[2], d64[3]);
      break;
  }
}

void jc_rg_init4i(int64_t o, int32_t a, int32_t s, int32_t x0, int32_t x1) {
  init_l32(o, (uint32_t)a, (uint32_t)s, (uint32_t)x0, (uint32_t)x1);
}
void jc_rg_l64x128_init4l(int64_t o, int64_t a, int64_t s, int64_t x0, int64_t x1) {
  init_l64x128(o, (uint64_t)a, (uint64_t)s, (uint64_t)x0, (uint64_t)x1);
}
void jc_rg_l64x256_init6l(int64_t o, int64_t a, int64_t s, int64_t x0, int64_t x1, int64_t x2, int64_t x3) {
  init_l64x256(o, (uint64_t)a, (uint64_t)s, (uint64_t)x0, (uint64_t)x1, (uint64_t)x2, (uint64_t)x3);
}
void jc_rg_l64x1024_init18l(int64_t o, int64_t a, int64_t s,
                            int64_t x0, int64_t x1, int64_t x2, int64_t x3,
                            int64_t x4, int64_t x5, int64_t x6, int64_t x7,
                            int64_t x8, int64_t x9, int64_t x10, int64_t x11,
                            int64_t x12, int64_t x13, int64_t x14, int64_t x15) {
  uint64_t x[16] = {(uint64_t)x0,(uint64_t)x1,(uint64_t)x2,(uint64_t)x3,(uint64_t)x4,(uint64_t)x5,(uint64_t)x6,(uint64_t)x7,
                    (uint64_t)x8,(uint64_t)x9,(uint64_t)x10,(uint64_t)x11,(uint64_t)x12,(uint64_t)x13,(uint64_t)x14,(uint64_t)x15};
  init_l64x1024(o, (uint64_t)a, (uint64_t)s, x);
}
void jc_rg_l128x128_init6l(int64_t o, int64_t ah, int64_t al, int64_t sh, int64_t sl, int64_t x0, int64_t x1) {
  init_l128x128(o, (uint64_t)ah, (uint64_t)al, (uint64_t)sh, (uint64_t)sl, (uint64_t)x0, (uint64_t)x1);
}
void jc_rg_l128x256_init8l(int64_t o, int64_t ah, int64_t al, int64_t sh, int64_t sl,
                           int64_t x0, int64_t x1, int64_t x2, int64_t x3) {
  init_l128x256(o, (uint64_t)ah, (uint64_t)al, (uint64_t)sh, (uint64_t)sl,
                (uint64_t)x0, (uint64_t)x1, (uint64_t)x2, (uint64_t)x3);
}
void jc_rg_l128x1024_init20l(int64_t o, int64_t ah, int64_t al, int64_t sh, int64_t sl,
                             int64_t x0, int64_t x1, int64_t x2, int64_t x3,
                             int64_t x4, int64_t x5, int64_t x6, int64_t x7,
                             int64_t x8, int64_t x9, int64_t x10, int64_t x11,
                             int64_t x12, int64_t x13, int64_t x14, int64_t x15) {
  uint64_t x[16] = {(uint64_t)x0,(uint64_t)x1,(uint64_t)x2,(uint64_t)x3,(uint64_t)x4,(uint64_t)x5,(uint64_t)x6,(uint64_t)x7,
                    (uint64_t)x8,(uint64_t)x9,(uint64_t)x10,(uint64_t)x11,(uint64_t)x12,(uint64_t)x13,(uint64_t)x14,(uint64_t)x15};
  init_l128x1024(o, (uint64_t)ah, (uint64_t)al, (uint64_t)sh, (uint64_t)sl, x);
}
void jc_rg_xoroshiro_init2l(int64_t o, int64_t x0, int64_t x1) {
  init_xoroshiro(o, (uint64_t)x0, (uint64_t)x1);
}
void jc_rg_xoshiro_init4l(int64_t o, int64_t x0, int64_t x1, int64_t x2, int64_t x3) {
  init_xoshiro(o, (uint64_t)x0, (uint64_t)x1, (uint64_t)x2, (uint64_t)x3);
}
void jc_rg_init_seed(int64_t o, int64_t seed) {
  int alg = rg_alg_of(o);
  if (alg < 0) return;
  rg_init_seed_alg(o, alg, (uint64_t)seed);
}
void jc_rg_init_default(int64_t o) {
  int alg = rg_alg_of(o);
  if (alg < 0) return;
  rg_init_seed_alg(o, alg, rg_default_next());
}
void jc_rg_init_bytes(int64_t o, int64_t arr) {
  int alg = rg_alg_of(o);
  if (alg < 0) return;
  rg_init_bytes_alg(o, alg, arr);
}

/* ---- algorithm steps ---- */

static uint32_t rg_l32_nextInt(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint32_t a = (uint32_t)p[0], s = (uint32_t)p[1], x0 = (uint32_t)p[2], x1 = (uint32_t)p[3];
  uint32_t result = rg_mix_lea32(s + x0);
  s = 0xadb4a92dU * s + a;
  uint32_t q0 = x0, q1 = x1;
  q1 ^= q0;
  q0 = rg_rotl32(q0, 26);
  q0 = q0 ^ q1 ^ (q1 << 9);
  q1 = rg_rotl32(q1, 13);
  p[1] = s; p[2] = q0; p[3] = q1;
  return result;
}

static uint64_t rg_l64x128_next(int64_t o, int starstar) {
  uint64_t *p = rg_slots(o);
  uint64_t a = p[0], s = p[1], x0 = p[2], x1 = p[3];
  uint64_t result = starstar ? (rg_rotl64((s + x0) * 5ULL, 7) * 9ULL) : rg_mix_lea64(s + x0);
  s = 0xd1342543de82ef95ULL * s + a;
  uint64_t q0 = x0, q1 = x1;
  q1 ^= q0;
  q0 = rg_rotl64(q0, 24);
  q0 = q0 ^ q1 ^ (q1 << 16);
  q1 = rg_rotl64(q1, 37);
  p[1] = s; p[2] = q0; p[3] = q1;
  return result;
}

static uint64_t rg_l64x256_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t a = p[0], s = p[1], x0 = p[2], x1 = p[3], x2 = p[4], x3 = p[5];
  uint64_t result = rg_mix_lea64(s + x0);
  s = 0xd1342543de82ef95ULL * s + a;
  uint64_t t = x1 << 17;
  x2 ^= x0; x3 ^= x1; x1 ^= x2; x0 ^= x3; x2 ^= t; x3 = rg_rotl64(x3, 45);
  p[1] = s; p[2] = x0; p[3] = x1; p[4] = x2; p[5] = x3;
  return result;
}

static uint64_t rg_l64x1024_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t a = p[0], s = p[1];
  int q = (int)p[2];
  int np = (q + 1) & 15;
  uint64_t s0 = p[3 + np];
  uint64_t s15 = p[3 + q];
  uint64_t result = rg_mix_lea64(s + s0);
  s = 0xd1342543de82ef95ULL * s + a;
  s15 ^= s0;
  p[3 + q] = rg_rotl64(s0, 25) ^ s15 ^ (s15 << 27);
  p[3 + np] = rg_rotl64(s15, 36);
  p[1] = s; p[2] = (uint64_t)np;
  return result;
}

static void rg_l128_lcg(uint64_t *ah, uint64_t *al, uint64_t *sh, uint64_t *sl) {
  const uint64_t ML = 0xd605bbb58c8abbfdULL;
  uint64_t u = ML * *sl;
  *sh = (ML * *sh) + rg_umul_high(ML, *sl) + *sl + *ah;
  *sl = u + *al;
  if (*sl < u) ++*sh;
}

static uint64_t rg_l128x128_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t ah = p[0], al = p[1], sh = p[2], sl = p[3], x0 = p[4], x1 = p[5];
  uint64_t result = rg_mix_lea64(sh + x0);
  rg_l128_lcg(&ah, &al, &sh, &sl);
  uint64_t q0 = x0, q1 = x1;
  q1 ^= q0;
  q0 = rg_rotl64(q0, 24);
  q0 = q0 ^ q1 ^ (q1 << 16);
  q1 = rg_rotl64(q1, 37);
  p[2] = sh; p[3] = sl; p[4] = q0; p[5] = q1;
  return result;
}

static uint64_t rg_l128x256_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t ah = p[0], al = p[1], sh = p[2], sl = p[3];
  uint64_t x0 = p[4], x1 = p[5], x2 = p[6], x3 = p[7];
  uint64_t result = rg_mix_lea64(sh + x0);
  rg_l128_lcg(&ah, &al, &sh, &sl);
  uint64_t t = x1 << 17;
  x2 ^= x0; x3 ^= x1; x1 ^= x2; x0 ^= x3; x2 ^= t; x3 = rg_rotl64(x3, 45);
  p[2] = sh; p[3] = sl; p[4] = x0; p[5] = x1; p[6] = x2; p[7] = x3;
  return result;
}

static uint64_t rg_l128x1024_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t ah = p[0], al = p[1], sh = p[2], sl = p[3];
  int q = (int)p[4];
  int np = (q + 1) & 15;
  uint64_t s0 = p[5 + np];
  uint64_t s15 = p[5 + q];
  uint64_t result = rg_mix_lea64(sh + s0);
  rg_l128_lcg(&ah, &al, &sh, &sl);
  s15 ^= s0;
  p[5 + q] = rg_rotl64(s0, 25) ^ s15 ^ (s15 << 27);
  p[5 + np] = rg_rotl64(s15, 36);
  p[2] = sh; p[3] = sl; p[4] = (uint64_t)np;
  return result;
}

static uint64_t rg_xoroshiro_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t s0 = p[0], s1 = p[1];
  uint64_t result = rg_rotl64(s0 + s1, 17) + s0;
  s1 ^= s0;
  p[0] = rg_rotl64(s0, 49) ^ s1 ^ (s1 << 21);
  p[1] = rg_rotl64(s1, 28);
  return result;
}

static uint64_t rg_xoshiro_next(int64_t o) {
  uint64_t *p = rg_slots(o);
  uint64_t x0 = p[0], x1 = p[1], x2 = p[2], x3 = p[3];
  uint64_t result = rg_rotl64(x0 + x3, 23) + x0;
  uint64_t t = x1 << 17;
  x2 ^= x0; x3 ^= x1; x1 ^= x2; x0 ^= x3; x2 ^= t; x3 = rg_rotl64(x3, 45);
  p[0] = x0; p[1] = x1; p[2] = x2; p[3] = x3;
  return result;
}

int64_t jc_rg_nextLong_raw(int64_t self) {
  int alg = rg_alg_of(self);
  switch (alg) {
    case RG_L32X64: {
      uint32_t r1 = rg_l32_nextInt(self);
      uint32_t r2 = rg_l32_nextInt(self);
      int64_t hi = (int64_t)(int32_t)r1;
      int64_t lo = (int64_t)(int32_t)r2;
      return (int64_t)(((uint64_t)hi << 32) ^ (uint64_t)lo);
    }
    case RG_L64X128: return (int64_t)rg_l64x128_next(self, 0);
    case RG_L64X128SS: return (int64_t)rg_l64x128_next(self, 1);
    case RG_L64X256: return (int64_t)rg_l64x256_next(self);
    case RG_L64X1024: return (int64_t)rg_l64x1024_next(self);
    case RG_L128X128: return (int64_t)rg_l128x128_next(self);
    case RG_L128X256: return (int64_t)rg_l128x256_next(self);
    case RG_L128X1024: return (int64_t)rg_l128x1024_next(self);
    case RG_XOROSHIRO: return (int64_t)rg_xoroshiro_next(self);
    case RG_XOSHIRO: return (int64_t)rg_xoshiro_next(self);
    default: return 0;
  }
}

int64_t jc_rg_nextLong(int64_t self) { return jc_rg_nextLong_raw(self); }

int32_t jc_rg_nextInt(int64_t self) {
  if (rg_alg_of(self) == RG_L32X64) return (int32_t)rg_l32_nextInt(self);
  return (int32_t)((uint64_t)jc_rg_nextLong_raw(self) >> 32);
}

static int32_t rg_nextInt_self(int64_t self) {
  if (rg_alg_of(self) == RG_L32X64) return (int32_t)rg_l32_nextInt(self);
  return (int32_t)((uint64_t)jc_rg_nextLong_raw(self) >> 32);
}

int32_t jc_rg_nextBoolean(int64_t self) { return rg_nextInt_self(self) < 0; }

static int64_t rg_double_bits(double d) {
  int64_t b;
  __builtin_memcpy(&b, &d, sizeof b);
  return b;
}
static double rg_bits_double(int64_t b) {
  double d;
  __builtin_memcpy(&d, &b, sizeof d);
  return d;
}
static int64_t rg_float_bits(float f) {
  int32_t b;
  __builtin_memcpy(&b, &f, sizeof b);
  return (int64_t)(uint32_t)b;
}
static float rg_bits_float(int64_t b) {
  uint32_t u = (uint32_t)b;
  float f;
  __builtin_memcpy(&f, &u, sizeof f);
  return f;
}

int64_t jc_rg_nextDouble(int64_t self) {
  uint64_t v = (uint64_t)jc_rg_nextLong_raw(self) >> 11;
  double d = (double)v * 0x1.0p-53;
  return rg_double_bits(d);
}
int64_t jc_rg_nextFloat(int64_t self) {
  uint32_t v = (uint32_t)rg_nextInt_self(self) >> 8;
  float f = (float)v * 0x1.0p-24f;
  return rg_float_bits(f);
}
int64_t jc_rg_nextGaussian(int64_t self) {
  return rg_double_bits(jc_randomzig_gaussian(self));
}
int64_t jc_rg_nextExponential(int64_t self) {
  return rg_double_bits(jc_randomzig_exp(self));
}
int64_t jc_rg_nextGaussian_scale(int64_t self, int64_t mean_bits, int64_t sd_bits) {
  double mean = rg_bits_double(mean_bits);
  double sd = rg_bits_double(sd_bits);
  if (sd < 0.0) rg_throw_iae("standard deviation must be non-negative");
  return rg_double_bits(mean + sd * jc_randomzig_gaussian(self));
}
int32_t jc_rg_is_deprecated(int64_t self) { (void)self; return 0; }

static void rg_check_bound_int(int32_t bound) {
  if (bound <= 0) rg_throw_iae("bound must be positive");
}
static void rg_check_range_int(int32_t origin, int32_t bound) {
  if (origin >= bound) rg_throw_iae("bound must be greater than origin");
}
static void rg_check_bound_long(int64_t bound) {
  if (bound <= 0) rg_throw_iae("bound must be positive");
}
static void rg_check_range_long(int64_t origin, int64_t bound) {
  if (origin >= bound) rg_throw_iae("bound must be greater than origin");
}
static void rg_check_bound_double(double bound) {
  if (!(0.0 < bound && bound < INFINITY)) rg_throw_iae("bound must be finite and positive");
}
static void rg_check_range_double(double origin, double bound) {
  if (!(-INFINITY < origin && origin < bound && bound < INFINITY))
    rg_throw_iae("bound must be greater than origin");
}
static void rg_check_bound_float(float bound) {
  if (!(0.0f < bound && bound < INFINITY)) rg_throw_iae("bound must be finite and positive");
}
static void rg_check_range_float(float origin, float bound) {
  if (!(-INFINITY < origin && origin < bound && bound < INFINITY))
    rg_throw_iae("bound must be greater than origin");
}

static int32_t rg_bounded_int(int64_t self, int32_t bound) {
  uint32_t m = (uint32_t)bound - 1;
  int32_t r = rg_nextInt_self(self);
  if (((uint32_t)bound & m) == 0) return (int32_t)((uint32_t)r & m);
  int32_t u = (int32_t)((uint32_t)r >> 1);
  for (;;) {
    int32_t cand = (int32_t)((uint32_t)u % (uint32_t)bound);
    int32_t chk = (int32_t)((uint32_t)u + m - (uint32_t)cand);
    if (chk >= 0) return cand;
    u = (int32_t)((uint32_t)rg_nextInt_self(self) >> 1);
  }
}
static int32_t rg_bounded_int_range(int64_t self, int32_t origin, int32_t bound) {
  int32_t r = rg_nextInt_self(self);
  if (origin < bound) {
    uint32_t n = (uint32_t)bound - (uint32_t)origin;
    uint32_t m = n - 1;
    if ((n & m) == 0) {
      r = (int32_t)(((uint32_t)r & m) + (uint32_t)origin);
    } else if ((int32_t)n > 0) {
      int32_t u = (int32_t)((uint32_t)r >> 1);
      for (;;) {
        int32_t cand = (int32_t)((uint32_t)u % n);
        int32_t chk = (int32_t)((uint32_t)u + m - (uint32_t)cand);
        if (chk >= 0) { r = cand; break; }
        u = (int32_t)((uint32_t)rg_nextInt_self(self) >> 1);
      }
      r += origin;
    } else {
      while (r < origin || r >= bound) r = rg_nextInt_self(self);
    }
  }
  return r;
}

static int64_t rg_bounded_long(int64_t self, int64_t bound) {
  uint64_t m = (uint64_t)bound - 1;
  int64_t r = jc_rg_nextLong_raw(self);
  if (((uint64_t)bound & m) == 0) return (int64_t)((uint64_t)r & m);
  uint64_t u = (uint64_t)r >> 1;
  for (;;) {
    int64_t cand = (int64_t)(u % (uint64_t)bound);
    int64_t chk = (int64_t)(u + m - (uint64_t)cand);
    if (chk >= 0) return cand;
    u = (uint64_t)jc_rg_nextLong_raw(self) >> 1;
  }
}
static int64_t rg_bounded_long_range(int64_t self, int64_t origin, int64_t bound) {
  int64_t r = jc_rg_nextLong_raw(self);
  if (origin < bound) {
    uint64_t n = (uint64_t)bound - (uint64_t)origin;
    uint64_t m = n - 1;
    if ((n & m) == 0) {
      r = (int64_t)(((uint64_t)r & m) + (uint64_t)origin);
    } else if ((int64_t)n > 0) {
      uint64_t u = (uint64_t)r >> 1;
      for (;;) {
        int64_t cand = (int64_t)(u % n);
        int64_t chk = (int64_t)(u + m - (uint64_t)cand);
        if (chk >= 0) { r = cand; break; }
        u = (uint64_t)jc_rg_nextLong_raw(self) >> 1;
      }
      r += origin;
    } else {
      while (r < origin || r >= bound) r = jc_rg_nextLong_raw(self);
    }
  }
  return r;
}

static double rg_next_double_self(int64_t self) {
  return rg_bits_double(jc_rg_nextDouble(self));
}
static float rg_next_float_self(int64_t self) {
  return rg_bits_float(jc_rg_nextFloat(self));
}

static double rg_next_down_double(double d) {
  if (isnan(d) || d == -INFINITY) return d;
  if (d == 0.0) return -0x1.0p-1074;
  if (d == INFINITY) return 1.7976931348623157e308;
  uint64_t bits;
  __builtin_memcpy(&bits, &d, 8);
  if (d > 0) bits--; else bits++;
  __builtin_memcpy(&d, &bits, 8);
  return d;
}
static float rg_next_down_float(float f) {
  if (isnan(f) || f == -INFINITY) return f;
  if (f == 0.0f) return -1.4e-45f;
  if (f == INFINITY) return 3.4028234e38f;
  uint32_t bits;
  __builtin_memcpy(&bits, &f, 4);
  if (f > 0) bits--; else bits++;
  __builtin_memcpy(&f, &bits, 4);
  return f;
}

int32_t jc_rg_nextInt_bound(int64_t self, int32_t bound) {
  rg_check_bound_int(bound);
  return rg_bounded_int(self, bound);
}
int32_t jc_rg_nextInt_range(int64_t self, int32_t origin, int32_t bound) {
  rg_check_range_int(origin, bound);
  return rg_bounded_int_range(self, origin, bound);
}
int64_t jc_rg_nextLong_bound(int64_t self, int64_t bound) {
  rg_check_bound_long(bound);
  return rg_bounded_long(self, bound);
}
int64_t jc_rg_nextLong_range(int64_t self, int64_t origin, int64_t bound) {
  rg_check_range_long(origin, bound);
  return rg_bounded_long_range(self, origin, bound);
}
int64_t jc_rg_nextDouble_bound(int64_t self, int64_t bound_bits) {
  double bound = rg_bits_double(bound_bits);
  rg_check_bound_double(bound);
  double r = rg_next_double_self(self) * bound;
  if (r >= bound) r = rg_next_down_double(bound);
  return rg_double_bits(r);
}
int64_t jc_rg_nextDouble_range(int64_t self, int64_t origin_bits, int64_t bound_bits) {
  double origin = rg_bits_double(origin_bits);
  double bound = rg_bits_double(bound_bits);
  rg_check_range_double(origin, bound);
  double r = rg_next_double_self(self);
  if (bound - origin < INFINITY) {
    r = r * (bound - origin) + origin;
  } else {
    double halfOrigin = 0.5 * origin;
    r = (r * (0.5 * bound - halfOrigin) + halfOrigin) * 2.0;
  }
  if (r >= bound) r = rg_next_down_double(bound);
  return rg_double_bits(r);
}
int64_t jc_rg_nextFloat_bound(int64_t self, int64_t bound_bits) {
  float bound = rg_bits_float(bound_bits);
  rg_check_bound_float(bound);
  float r = rg_next_float_self(self) * bound;
  if (r >= bound) r = rg_next_down_float(bound);
  return rg_float_bits(r);
}
int64_t jc_rg_nextFloat_range(int64_t self, int64_t origin_bits, int64_t bound_bits) {
  float origin = rg_bits_float(origin_bits);
  float bound = rg_bits_float(bound_bits);
  rg_check_range_float(origin, bound);
  float r = rg_next_float_self(self);
  if (bound - origin < INFINITY) {
    r = r * (bound - origin) + origin;
  } else {
    float halfOrigin = 0.5f * origin;
    r = (r * (0.5f * bound - halfOrigin) + halfOrigin) * 2.0f;
  }
  if (r >= bound) r = rg_next_down_float(bound);
  return rg_float_bits(r);
}

void jc_rg_nextBytes(int64_t self, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t len = a->length;
  int8_t *bytes = (int8_t *)a->data;
  int32_t i = 0;
  for (int32_t words = len >> 3; words-- > 0; ) {
    uint64_t rnd = (uint64_t)jc_rg_nextLong_raw(self);
    for (int n = 8; n-- > 0; rnd >>= 8) bytes[i++] = (int8_t)rnd;
  }
  if (i < len) {
    uint64_t rnd = (uint64_t)jc_rg_nextLong_raw(self);
    while (i < len) { bytes[i++] = (int8_t)rnd; rnd >>= 8; }
  }
}

/* ---- split / jump / leap / copy ---- */

static int64_t rg_split_with(int64_t ctor, int64_t source, int64_t brine) {
  int alg = rg_alg_of(ctor);
  int64_t o = rg_alloc_class(rg_class_names[alg]);
  switch (alg) {
    case RG_L32X64:
      init_l32(o, ((uint32_t)brine) << 1, (uint32_t)rg_nextInt_self(source),
               (uint32_t)rg_nextInt_self(source), (uint32_t)rg_nextInt_self(source));
      break;
    case RG_L64X128:
    case RG_L64X128SS:
      init_l64x128(o, (uint64_t)brine << 1, (uint64_t)jc_rg_nextLong_raw(source),
                   (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source));
      break;
    case RG_L64X256:
      init_l64x256(o, (uint64_t)brine << 1, (uint64_t)jc_rg_nextLong_raw(source),
                   (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source),
                   (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source));
      break;
    case RG_L64X1024: {
      uint64_t x[16];
      uint64_t a = (uint64_t)brine << 1;
      uint64_t s = (uint64_t)jc_rg_nextLong_raw(source);
      for (int i = 0; i < 16; i++) x[i] = (uint64_t)jc_rg_nextLong_raw(source);
      init_l64x1024(o, a, s, x);
      break;
    }
    case RG_L128X128:
      init_l128x128(o, (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)brine << 1,
                    (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source),
                    (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source));
      break;
    case RG_L128X256:
      init_l128x256(o, (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)brine << 1,
                    (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source),
                    (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source),
                    (uint64_t)jc_rg_nextLong_raw(source), (uint64_t)jc_rg_nextLong_raw(source));
      break;
    case RG_L128X1024: {
      uint64_t ah = (uint64_t)jc_rg_nextLong_raw(source);
      uint64_t al = (uint64_t)brine << 1;
      uint64_t sh = (uint64_t)jc_rg_nextLong_raw(source);
      uint64_t sl = (uint64_t)jc_rg_nextLong_raw(source);
      uint64_t x[16];
      for (int i = 0; i < 16; i++) x[i] = (uint64_t)jc_rg_nextLong_raw(source);
      init_l128x1024(o, ah, al, sh, sl, x);
      break;
    }
    default:
      return 0;
  }
  return o;
}

int64_t jc_rg_split_source(int64_t self, int64_t source) {
  if (source == 0) jc_throw_null();
  int64_t brine = jc_rg_nextLong_raw(source);
  return rg_split_with(self, source, brine);
}
int64_t jc_rg_split_brine(int64_t self, int64_t source, int64_t brine) {
  if (source == 0) jc_throw_null();
  return rg_split_with(self, source, brine);
}
int64_t jc_rg_split(int64_t self) {
  return jc_rg_split_source(self, self);
}

int64_t jc_rg_copy(int64_t self) {
  int alg = rg_alg_of(self);
  if (alg < 0) return 0;
  int64_t o = rg_alloc_class(rg_class_names[alg]);
  uint64_t *src = rg_slots(self), *dst = rg_slots(o);
  int n = 0;
  switch (alg) {
    case RG_XOROSHIRO: n = 2; break;
    case RG_XOSHIRO: n = 4; break;
    default: return 0;
  }
  for (int i = 0; i < n; i++) dst[i] = src[i];
  return o;
}

static void rg_jump_algorithm(int64_t self, const uint64_t *table, int nwords) {
  int alg = rg_alg_of(self);
  if (alg != RG_XOROSHIRO && alg != RG_XOSHIRO) return;
  uint64_t *p = rg_slots(self);
  uint64_t s0 = 0, s1 = 0, s2 = 0, s3 = 0;
  for (int i = 0; i < nwords; i++) {
    for (int b = 0; b < 64; b++) {
      if (table[i] & (1ULL << b)) {
        s0 ^= p[0]; s1 ^= p[1];
        if (alg == RG_XOSHIRO) { s2 ^= p[2]; s3 ^= p[3]; }
      }
      (void)jc_rg_nextLong_raw(self);
    }
  }
  p[0] = s0; p[1] = s1;
  if (alg == RG_XOSHIRO) { p[2] = s2; p[3] = s3; }
}

void jc_rg_jump(int64_t self) {
  static const uint64_t xoro_jump[2] = {0x2bd7a6a6e99c2ddcULL, 0x0992ccaf6a6fca05ULL};
  static const uint64_t xoshiro_jump[4] = {0x180ec6d33cfd0abaULL, 0xd5a61266f0c9392cULL,
                                           0xa9582618e03fc9aaULL, 0x39abdc4529b1661cULL};
  if (rg_alg_of(self) == RG_XOROSHIRO) rg_jump_algorithm(self, xoro_jump, 2);
  else if (rg_alg_of(self) == RG_XOSHIRO) rg_jump_algorithm(self, xoshiro_jump, 4);
}
void jc_rg_leap(int64_t self) {
  static const uint64_t xoro_leap[2] = {0x360fd5f2cf8d5d99ULL, 0x9c6e6877736c46e3ULL};
  static const uint64_t xoshiro_leap[4] = {0x76e15d3efefdcbbfULL, 0xc5004e441c522fb3ULL,
                                           0x77710069854ee241ULL, 0x39109bb02acbe635ULL};
  if (rg_alg_of(self) == RG_XOROSHIRO) rg_jump_algorithm(self, xoro_leap, 2);
  else if (rg_alg_of(self) == RG_XOSHIRO) rg_jump_algorithm(self, xoshiro_leap, 4);
}
int64_t jc_rg_jumpDistance(int64_t self) {
  int alg = rg_alg_of(self);
  double d = alg == RG_XOROSHIRO ? 0x1.0p64 : 0x1.0p128;
  return rg_double_bits(d);
}
int64_t jc_rg_leapDistance(int64_t self) {
  int alg = rg_alg_of(self);
  double d = alg == RG_XOROSHIRO ? 0x1.0p96 : 0x1.0p192;
  return rg_double_bits(d);
}

/* ---- streams ---- */

static int64_t rg_supplier_new(const char *cls, int64_t gen, int64_t a, int64_t b) {
  int64_t o = rg_alloc_class(cls);
  uint64_t *p = rg_slots(o);
  p[0] = (uint64_t)gen; p[1] = (uint64_t)a; p[2] = (uint64_t)b;
  return o;
}

int32_t jc_rg_supplier_int(int64_t self) {
  uint64_t *p = rg_slots(self);
  int64_t gen = (int64_t)p[0];
  int32_t origin = (int32_t)p[1];
  int32_t bound = (int32_t)p[2];
  if (bound == 0) return rg_nextInt_self(gen);
  return rg_bounded_int_range(gen, origin, bound);
}
int64_t jc_rg_supplier_long(int64_t self) {
  uint64_t *p = rg_slots(self);
  int64_t gen = (int64_t)p[0];
  int64_t origin = (int64_t)p[1];
  int64_t bound = (int64_t)p[2];
  if (bound == 0) return jc_rg_nextLong_raw(gen);
  return rg_bounded_long_range(gen, origin, bound);
}
int64_t jc_rg_supplier_double(int64_t self) {
  uint64_t *p = rg_slots(self);
  int64_t gen = (int64_t)p[0];
  int64_t origin = (int64_t)p[1];
  int64_t bound = (int64_t)p[2];
  if (bound == 0) return jc_rg_nextDouble(gen);
  return jc_rg_nextDouble_range(gen, origin, bound);
}

static int64_t rg_make_int_stream(int64_t self, int32_t hasBounds, int32_t origin, int32_t bound, int32_t hasSize, int64_t size) {
  if (hasSize && size < 0) rg_throw_iae("size must be non-negative");
  int64_t sup = rg_supplier_new("jc/RandomIntSupplier", self, hasBounds ? (uint64_t)(uint32_t)origin : 0,
                                hasBounds ? (uint64_t)(uint32_t)bound : 0);
  int64_t st = jc_intstream_generate(sup);
  return hasSize ? jc_stream_limit(st, size) : st;
}
static int64_t rg_make_long_stream(int64_t self, int32_t hasBounds, int64_t origin, int64_t bound, int32_t hasSize, int64_t size) {
  if (hasSize && size < 0) rg_throw_iae("size must be non-negative");
  int64_t sup = rg_supplier_new("jc/RandomLongSupplier", self, hasBounds ? origin : 0, hasBounds ? bound : 0);
  int64_t st = jc_longstream_generate(sup);
  return hasSize ? jc_stream_limit(st, size) : st;
}
static int64_t rg_make_double_stream(int64_t self, int32_t hasBounds, int64_t origin, int64_t bound, int32_t hasSize, int64_t size) {
  if (hasSize && size < 0) rg_throw_iae("size must be non-negative");
  int64_t sup = rg_supplier_new("jc/RandomDoubleSupplier", self, hasBounds ? origin : 0, hasBounds ? bound : 0);
  int64_t st = jc_doublestream_generate(sup);
  return hasSize ? jc_stream_limit(st, size) : st;
}

int64_t jc_rg_ints0(int64_t self) { return rg_make_int_stream(self, 0, 0, 0, 0, 0); }
int64_t jc_rg_ints_range(int64_t self, int32_t origin, int32_t bound) {
  rg_check_range_int(origin, bound);
  return rg_make_int_stream(self, 1, origin, bound, 0, 0);
}
int64_t jc_rg_ints_size(int64_t self, int64_t size) {
  if (size < 0) rg_throw_iae("size must be non-negative");
  return rg_make_int_stream(self, 0, 0, 0, 1, size);
}
int64_t jc_rg_ints_size_range(int64_t self, int64_t size, int32_t origin, int32_t bound) {
  if (size < 0) rg_throw_iae("size must be non-negative");
  rg_check_range_int(origin, bound);
  return rg_make_int_stream(self, 1, origin, bound, 1, size);
}
int64_t jc_rg_longs0(int64_t self) { return rg_make_long_stream(self, 0, 0, 0, 0, 0); }
int64_t jc_rg_longs_range(int64_t self, int64_t origin, int64_t bound) {
  rg_check_range_long(origin, bound);
  return rg_make_long_stream(self, 1, origin, bound, 0, 0);
}
int64_t jc_rg_longs_size(int64_t self, int64_t size) {
  if (size < 0) rg_throw_iae("size must be non-negative");
  return rg_make_long_stream(self, 0, 0, 0, 1, size);
}
int64_t jc_rg_longs_size_range(int64_t self, int64_t size, int64_t origin, int64_t bound) {
  if (size < 0) rg_throw_iae("size must be non-negative");
  rg_check_range_long(origin, bound);
  return rg_make_long_stream(self, 1, origin, bound, 1, size);
}
int64_t jc_rg_doubles0(int64_t self) { return rg_make_double_stream(self, 0, 0, 0, 0, 0); }
int64_t jc_rg_doubles_range(int64_t self, int64_t origin, int64_t bound) {
  rg_check_range_double(rg_bits_double(origin), rg_bits_double(bound));
  return rg_make_double_stream(self, 1, origin, bound, 0, 0);
}
int64_t jc_rg_doubles_size(int64_t self, int64_t size) {
  if (size < 0) rg_throw_iae("size must be non-negative");
  return rg_make_double_stream(self, 0, 0, 0, 1, size);
}
int64_t jc_rg_doubles_size_range(int64_t self, int64_t size, int64_t origin, int64_t bound) {
  if (size < 0) rg_throw_iae("size must be non-negative");
  rg_check_range_double(rg_bits_double(origin), rg_bits_double(bound));
  return rg_make_double_stream(self, 1, origin, bound, 1, size);
}

/* ---- factory ---- */

static int64_t rg_jstring_to_c_ascii(int64_t s, char *buf, size_t cap) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  size_t n = (size_t)str->length;
  if (n >= cap) n = cap - 1;
  for (size_t i = 0; i < n; i++) {
    uint32_t c = str->chars[i];
    buf[i] = (c < 128) ? (char)c : '?';
  }
  buf[n] = 0;
  return (int64_t)n;
}

static int rg_alg_from_name(int64_t name) {
  char buf[128];
  rg_jstring_to_c_ascii(name, buf, sizeof buf);
  for (int i = 0; i < RG_ALG_COUNT; i++) {
    if (strcmp(buf, rg_names[i]) == 0) return i;
  }
  return RG_NONE;
}

static int64_t rg_factory_new(int alg) {
  int64_t o = rg_alloc_class("java/util/random/RandomGeneratorFactory");
  rg_slots(o)[0] = (uint64_t)alg;
  return o;
}

int64_t jc_rg_factory_of(int64_t name) {
  if (name == 0) jc_throw_null();
  int alg = rg_alg_from_name(name);
  if (alg < 0) {
    char buf[128], msg[320];
    rg_jstring_to_c_ascii(name, buf, sizeof buf);
    snprintf(msg, sizeof msg,
             "No implementation of the random number generator algorithm \"%s\" is available", buf);
    rg_throw_iae(msg);
    return 0;
  }
  return rg_factory_new(alg);
}

int64_t jc_rg_factory_getDefault(void) { return rg_factory_new(RG_L32X64); }
int64_t jc_rg_default_generator(void) {
  int64_t o = rg_alloc_class(rg_class_names[RG_L32X64]);
  rg_init_seed_alg(o, RG_L32X64, rg_default_next());
  return o;
}

int64_t jc_rg_factory_all(void) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Object;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, RG_ALG_COUNT, 8);
  int64_t *elems = (int64_t *)a->data;
  for (int i = 0; i < RG_ALG_COUNT; i++) elems[i] = rg_factory_new(i);
  return jc_stream_of_array((int64_t)(intptr_t)a);
}

static int rg_factory_alg(int64_t self) {
  if (self == 0) jc_throw_null();
  return (int)rg_slots(self)[0];
}

int64_t jc_rg_factory_name(int64_t self) {
  const char *n = rg_names[rg_factory_alg(self)];
  return jc_string_from_utf8(n, (int32_t)strlen(n));
}
int64_t jc_rg_factory_group(int64_t self) {
  const char *n = rg_groups[rg_factory_alg(self)];
  return jc_string_from_utf8(n, (int32_t)strlen(n));
}
int32_t jc_rg_factory_stateBits(int64_t self) { return rg_state_bits[rg_factory_alg(self)]; }
int32_t jc_rg_factory_equidistribution(int64_t self) { return rg_equidistribution[rg_factory_alg(self)]; }
int64_t jc_rg_factory_period(int64_t self) {
  int alg = rg_factory_alg(self);
  jc_class *k = jc_class_for_name("java/math/BigInteger");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  const char *s = rg_periods[alg];
  int64_t str = jc_string_from_utf8(s, (int32_t)strlen(s));
  jc_bigint_init(o, str);
  return o;
}
int32_t jc_rg_factory_isStatistical(int64_t self) { (void)self; return 1; }
int32_t jc_rg_factory_isStochastic(int64_t self) { (void)self; return 0; }
int32_t jc_rg_factory_isHardware(int64_t self) { (void)self; return 0; }
int32_t jc_rg_factory_isArbitrarilyJumpable(int64_t self) { (void)self; return 0; }
int32_t jc_rg_factory_isJumpable(int64_t self) {
  int alg = rg_factory_alg(self);
  return alg == RG_XOROSHIRO || alg == RG_XOSHIRO;
}
int32_t jc_rg_factory_isLeapable(int64_t self) { return jc_rg_factory_isJumpable(self); }
int32_t jc_rg_factory_isSplittable(int64_t self) {
  int alg = rg_factory_alg(self);
  return alg >= RG_L32X64 && alg <= RG_L128X1024;
}
int32_t jc_rg_factory_isStreamable(int64_t self) { (void)self; return 1; }
int32_t jc_rg_factory_isDeprecated(int64_t self) { (void)self; return 0; }

int64_t jc_rg_factory_create(int64_t self) {
  int alg = rg_factory_alg(self);
  int64_t o = rg_alloc_class(rg_class_names[alg]);
  rg_init_seed_alg(o, alg, rg_default_next());
  return o;
}
int64_t jc_rg_factory_create_seed(int64_t self, int64_t seed) {
  int alg = rg_factory_alg(self);
  int64_t o = rg_alloc_class(rg_class_names[alg]);
  rg_init_seed_alg(o, alg, (uint64_t)seed);
  return o;
}
int64_t jc_rg_factory_create_bytes(int64_t self, int64_t arr) {
  if (arr == 0) {
    jc_class *k = jc_class_for_name("java/lang/NullPointerException");
    jc_throw_class(k, "seed must not be null");
    return 0;
  }
  int alg = rg_factory_alg(self);
  int64_t o = rg_alloc_class(rg_class_names[alg]);
  rg_init_bytes_alg(o, alg, arr);
  return o;
}

int64_t jc_rg_of_cat(int64_t name, int32_t cat) {
  if (name == 0) jc_throw_null();
  int alg = rg_alg_from_name(name);
  if (alg < 0) {
    char buf[128], msg[320];
    rg_jstring_to_c_ascii(name, buf, sizeof buf);
    snprintf(msg, sizeof msg,
             "No implementation of the random number generator algorithm \"%s\" is available", buf);
    rg_throw_iae(msg);
    return 0;
  }
  int splittable = alg >= RG_L32X64 && alg <= RG_L128X1024;
  int jumpable = alg == RG_XOROSHIRO || alg == RG_XOSHIRO;
  int ok = 1;
  const char *catname = "RandomGenerator";
  switch (cat) {
    case 0: ok = 1; catname = "RandomGenerator"; break;
    case 1: ok = 1; catname = "StreamableGenerator"; break;
    case 2: ok = splittable; catname = "SplittableGenerator"; break;
    case 3: ok = jumpable; catname = "JumpableGenerator"; break;
    case 4: ok = jumpable; catname = "LeapableGenerator"; break;
    case 5: ok = 0; catname = "ArbitrarilyJumpableGenerator"; break;
  }
  if (!ok) {
    char buf[128], msg[400];
    rg_jstring_to_c_ascii(name, buf, sizeof buf);
    snprintf(msg, sizeof msg,
             "The random number generator algorithm \"%s\" is not implemented with the interface \"%s\"",
             buf, catname);
    rg_throw_iae(msg);
    return 0;
  }
  int64_t o = rg_alloc_class(rg_class_names[alg]);
  rg_init_seed_alg(o, alg, rg_default_next());
  return o;
}
