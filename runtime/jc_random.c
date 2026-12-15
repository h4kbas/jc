/* java.util.Random with the exact java.util.Random LCG. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define JC_RND_MULT 0x5DEECE66DLL
#define JC_RND_ADD 0xBLL
#define JC_RND_MASK ((1LL << 48) - 1)

static int64_t *rnd_slot(int64_t o) {
  if (o == 0) jc_throw_null();
  return (int64_t *)((char *)(intptr_t)o + 8);
}

static int32_t rnd_next(int64_t o, int32_t bits) {
  int64_t *seed = rnd_slot(o);
  *seed = (*seed * JC_RND_MULT + JC_RND_ADD) & JC_RND_MASK;
  return (int32_t)((uint64_t)*seed >> (48 - bits));
}

void jc_random_init(int64_t o) {
  int64_t seed = (int64_t)time(NULL) * 1000 + (int64_t)(intptr_t)o;
  jc_random_init_seed(o, seed);
}

void jc_random_init_seed(int64_t o, int64_t seed) {
  *rnd_slot(o) = (seed ^ JC_RND_MULT) & JC_RND_MASK;
}

void jc_random_setSeed(int64_t o, int64_t seed) {
  *rnd_slot(o) = (seed ^ JC_RND_MULT) & JC_RND_MASK;
}

int32_t jc_random_nextInt(int64_t o) { return rnd_next(o, 32); }

int32_t jc_random_nextIntBound(int64_t o, int32_t bound) {
  if (bound <= 0) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "bound must be positive");
    return 0;
  }
  if ((bound & -bound) == bound) {
    return (int32_t)((int64_t)bound * (int64_t)rnd_next(o, 31) >> 31);
  }
  int32_t bits, val;
  do {
    bits = rnd_next(o, 31);
    val = bits % bound;
  } while (bits - val + (bound - 1) < 0);
  return val;
}

int64_t jc_random_nextLong(int64_t o) {
  return ((int64_t)rnd_next(o, 32) << 32) + (int64_t)rnd_next(o, 32);
}

int32_t jc_random_nextBoolean(int64_t o) { return rnd_next(o, 1) != 0; }

int64_t jc_random_nextDouble(int64_t o) {
  int64_t hi = (int64_t)rnd_next(o, 26);
  int64_t lo = (int64_t)rnd_next(o, 27);
  double d = (double)((hi << 27) + lo) * (1.0 / 9007199254740992.0);
  int64_t bits;
  __builtin_memcpy(&bits, &d, sizeof bits);
  return bits;
}

int64_t jc_random_nextFloat(int64_t o) {
  float f = (float)rnd_next(o, 24) / (float)(1 << 24);
  uint32_t bits;
  __builtin_memcpy(&bits, &f, sizeof bits);
  return (int64_t)bits;
}

/* Math.random uses one shared Random instance. */
int64_t jc_math_random(void) {
  static int64_t shared;
  if (shared == 0) {
    shared = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Random"));
    jc_random_init(shared);
  }
  return jc_random_nextDouble(shared);
}
