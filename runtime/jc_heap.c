/* Heap sizing, limits and reference-representation policy.
 *
 * jc objects are collected by the Boehm-Demers-Weiser conservative collector.
 * Heap limits are configured before GC_INIT and exposed to Runtime and the
 * java.lang.management beans.  References are full-width native pointers,
 * which lets the same object model address heaps beyond 4 GiB without a
 * compressed-oops base/shift pair; the strategy hooks still let callers query
 * (and configure) the representation explicitly. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#ifndef JC_NO_GC
#include <gc.h>
#endif

#define JC_DEFAULT_INITIAL_HEAP (4ull * 1024ull * 1024ull)
#if SIZE_MAX > 0xffffffffull
#define JC_DEFAULT_MAX_HEAP (8ull * 1024ull * 1024ull * 1024ull)
#else
#define JC_DEFAULT_MAX_HEAP (2ull * 1024ull * 1024ull * 1024ull)
#endif

static size_t g_heap_max = (size_t)JC_DEFAULT_MAX_HEAP;
static size_t g_heap_initial = (size_t)JC_DEFAULT_INITIAL_HEAP;
static int32_t g_heap_max_explicit;
static int32_t g_heap_initial_explicit;
static int32_t g_ref_compressed_requested;
static jc_ref_strategy g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;

/* Parse a byte size with an optional K/M/G/T suffix (binary multiples) or a
 * trailing "b"/"ib".  Returns 1 when the whole string is a valid positive
 * size, 0 otherwise. */
int32_t jc_parse_memory_size(const char *s, uint64_t *out) {
  if (s == NULL || out == NULL) return 0;
  while (isspace((unsigned char)*s)) s++;
  if (*s == 0) return 0;
  errno = 0;
  char *end = NULL;
  unsigned long long value = strtoull(s, &end, 10);
  if (errno != 0 || end == s ||
      (value == 0 && !(end > s && *s == '0'))) {
    return 0;
  }
  while (*end != 0 && isspace((unsigned char)*end)) end++;
  unsigned long long mult = 1;
  if (*end != 0) {
    char c = (char)toupper((unsigned char)*end);
    switch (c) {
      case 'K': mult = 1024ull; break;
      case 'M': mult = 1024ull * 1024ull; break;
      case 'G': mult = 1024ull * 1024ull * 1024ull; break;
      case 'T': mult = 1024ull * 1024ull * 1024ull * 1024ull; break;
      case 'B': mult = 1; break;
      default: return 0;
    }
    end++;
    if (*end != 0) {
      if (toupper((unsigned char)*end) == 'I') end++;
      if (toupper((unsigned char)*end) == 'B') end++;
    }
    while (*end != 0 && isspace((unsigned char)*end)) end++;
    if (*end != 0) return 0;
  }
  if (value > (unsigned long long)SIZE_MAX / mult) return 0;
  uint64_t total = (uint64_t)value * mult;
  if (total == 0 || total > (uint64_t)INT64_MAX) return 0;
  *out = total;
  return 1;
}

static int32_t env_size(const char *name, size_t *out) {
  const char *v = getenv(name);
  if (v == NULL || v[0] == 0) return 0;
  uint64_t parsed = 0;
  if (!jc_parse_memory_size(v, &parsed)) return 0;
  *out = (size_t)parsed;
  return 1;
}

void jc_heap_configure(void) {
  size_t v = 0;
  g_heap_max = (size_t)JC_DEFAULT_MAX_HEAP;
  g_heap_initial = (size_t)JC_DEFAULT_INITIAL_HEAP;
  g_heap_max_explicit = 0;
  g_heap_initial_explicit = 0;

  if (env_size("JC_MAX_HEAP", &v)) {
    g_heap_max = v;
    g_heap_max_explicit = 1;
  }
  if (env_size("JC_INITIAL_HEAP", &v) || env_size("JC_MIN_HEAP", &v)) {
    g_heap_initial = v;
    g_heap_initial_explicit = 1;
  }
  if (g_heap_max == 0) g_heap_max = (size_t)JC_DEFAULT_MAX_HEAP;
  if (g_heap_initial > g_heap_max) g_heap_initial = g_heap_max;

  /* Reference representation strategy.  The native object model stores full
   * pointers; "auto" therefore selects the uncompressed 64-bit strategy.  A
   * compressed request is recorded for observability but falls back to full
   * pointers so GC tracing remains exact on every target. */
  const char *strategy = getenv("JC_REF_STRATEGY");
  g_ref_compressed_requested = 0;
  g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;
  if (strategy != NULL && strategy[0] != 0) {
    if (strcmp(strategy, "compressed") == 0 || strcmp(strategy, "auto") == 0) {
      if (strcmp(strategy, "compressed") == 0) g_ref_compressed_requested = 1;
      g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;
    } else if (strcmp(strategy, "uncompressed") == 0 || strcmp(strategy, "pointer") == 0 ||
               strcmp(strategy, "full") == 0) {
      g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;
    }
  }

#ifndef JC_NO_GC
  GC_set_max_heap_size((GC_word)g_heap_max);
  /* Heap exhaustion is reported as a catchable java.lang.OutOfMemoryError by
     the allocation wrappers, not as collector diagnostics on stderr. */
  GC_set_warn_proc(GC_ignore_warn_proc);
#endif
}

void jc_heap_after_gc_init(void) {
#ifndef JC_NO_GC
  size_t current = GC_get_heap_size();
  if (g_heap_initial > current) {
    size_t delta = g_heap_initial - current;
    if (g_heap_max > 0 && current + delta > g_heap_max) {
      delta = g_heap_max > current ? g_heap_max - current : 0;
    }
    if (delta > 0) (void)GC_expand_hp(delta);
  }
#else
  (void)g_heap_initial_explicit;
#endif
}

int64_t jc_heap_max_bytes(void) {
  return g_heap_max > 0 ? (int64_t)g_heap_max : -1;
}

int64_t jc_heap_initial_bytes(void) {
  return (int64_t)g_heap_initial;
}

int64_t jc_heap_total_bytes(void) {
#ifndef JC_NO_GC
  return (int64_t)GC_get_heap_size();
#else
  return 4ll * 1024ll * 1024ll;
#endif
}

int64_t jc_heap_free_bytes(void) {
#ifndef JC_NO_GC
  int64_t total = (int64_t)GC_get_heap_size();
  int64_t freeb = (int64_t)GC_get_free_bytes();
  if (freeb < 0) freeb = 0;
  if (freeb > total) freeb = total;
  return freeb;
#else
  return 2ll * 1024ll * 1024ll;
#endif
}

int64_t jc_heap_used_bytes(void) {
  int64_t total = jc_heap_total_bytes();
  int64_t freeb = jc_heap_free_bytes();
  int64_t used = total - freeb;
  return used < 0 ? 0 : used;
}

int64_t jc_heap_max_explicit(void) { return g_heap_max_explicit; }

jc_ref_strategy jc_ref_strategy_current(void) { return g_ref_strategy; }

const char *jc_ref_strategy_name(void) {
  return g_ref_strategy == JC_REF_STRATEGY_UNCOMPRESSED ? "uncompressed" : "compressed";
}

int32_t jc_ref_strategy_requested_compressed(void) { return g_ref_compressed_requested; }

int32_t jc_ref_is_compressed(void) {
  return g_ref_strategy == JC_REF_STRATEGY_COMPRESSED ? 1 : 0;
}
