/* Heap sizing, limits and reference-representation policy.
 *
 * jc objects are collected by the Boehm-Demers-Weiser conservative collector.
 * Heap limits are configured before GC_INIT and exposed to Runtime and the
 * java.lang.management beans.  The compressed-reference strategy represents
 * references held in managed reference slots as 32-bit handles into a dense
 * GC-scanned handle table (an equivalent of a compressed-oops base/shift
 * pair).  Handles are independent of the collector's address space, so the
 * compressed strategy works for heaps larger than 4 GiB as well.  Uncompressed
 * references remain full-width native pointers. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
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

/* Dense 32-bit compressed-reference handle table.  Slots are GC-allocated so
 * Boehm scans their object pointers and keeps referenced objects alive.  A
 * handle is a 1-based slot index; zero is null. */
typedef struct jc_cref_slot {
  int64_t obj;
  int32_t refs;
  int32_t next_free; /* 0-based index, or -1 */
} jc_cref_slot;

static jc_cref_slot *g_cref_slots;
static int32_t g_cref_cap;
static int32_t g_cref_used;
static int32_t g_cref_free = -1;
static int32_t g_cref_live;
static pthread_mutex_t g_cref_lock = PTHREAD_MUTEX_INITIALIZER;

static int32_t cref_grow_locked(int32_t need) {
  int32_t cap = g_cref_cap > 0 ? g_cref_cap : 256;
  while (cap < need) {
    if (cap > INT32_MAX / 2) return 0;
    cap *= 2;
  }
  jc_cref_slot *grown = (jc_cref_slot *)GC_MALLOC(sizeof(jc_cref_slot) * (size_t)cap);
  if (grown == NULL) return 0;
  memset(grown, 0, sizeof(jc_cref_slot) * (size_t)cap);
  if (g_cref_slots != NULL && g_cref_cap > 0) {
    memcpy(grown, g_cref_slots, sizeof(jc_cref_slot) * (size_t)g_cref_cap);
  }
  for (int32_t i = cap - 1; i >= g_cref_cap; i--) {
    grown[i].next_free = g_cref_free;
    g_cref_free = i;
  }
  g_cref_slots = grown;
  g_cref_cap = cap;
  return 1;
}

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

  uint64_t optv = 0;
  if (jc_vm_heap_max_bytes(&optv)) {
    g_heap_max = (size_t)optv;
    g_heap_max_explicit = 1;
  } else if (env_size("JC_MAX_HEAP", &v)) {
    g_heap_max = v;
    g_heap_max_explicit = 1;
  }
  if (jc_vm_heap_initial_bytes(&optv)) {
    g_heap_initial = (size_t)optv;
    g_heap_initial_explicit = 1;
  } else if (env_size("JC_INITIAL_HEAP", &v) || env_size("JC_MIN_HEAP", &v)) {
    g_heap_initial = v;
    g_heap_initial_explicit = 1;
  }
  if (g_heap_max == 0) g_heap_max = (size_t)JC_DEFAULT_MAX_HEAP;
  if (g_heap_initial > g_heap_max) g_heap_initial = g_heap_max;

  /* Reference representation strategy.  "auto" selects compressed 32-bit
   * handles on 64-bit targets; explicit "compressed" always selects them and
   * explicit "uncompressed"/"pointer"/"full" keeps full-width pointers. */
  const char *strategy = getenv("JC_REF_STRATEGY");
  g_ref_compressed_requested = 0;
  g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;
  int32_t ref_opt = jc_vm_ref_strategy_override();
  if (ref_opt == 1) {
    g_ref_compressed_requested = 1;
    g_ref_strategy = JC_REF_STRATEGY_COMPRESSED;
  } else if (ref_opt == 0) {
    g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;
  } else if (strategy != NULL && strategy[0] != 0) {
    if (strcmp(strategy, "compressed") == 0) {
      g_ref_compressed_requested = 1;
      g_ref_strategy = JC_REF_STRATEGY_COMPRESSED;
    } else if (strcmp(strategy, "auto") == 0) {
      g_ref_strategy = sizeof(void *) >= 8 ? JC_REF_STRATEGY_COMPRESSED
                                           : JC_REF_STRATEGY_UNCOMPRESSED;
    } else if (strcmp(strategy, "uncompressed") == 0 || strcmp(strategy, "pointer") == 0 ||
               strcmp(strategy, "full") == 0) {
      g_ref_strategy = JC_REF_STRATEGY_UNCOMPRESSED;
    } else {
      g_ref_strategy = sizeof(void *) >= 8 ? JC_REF_STRATEGY_COMPRESSED
                                           : JC_REF_STRATEGY_UNCOMPRESSED;
    }
  } else {
    g_ref_strategy = sizeof(void *) >= 8 ? JC_REF_STRATEGY_COMPRESSED
                                         : JC_REF_STRATEGY_UNCOMPRESSED;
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


/* ------------------------------------------------ compressed references */

int64_t jc_ref_compress(int64_t obj) {
  if (obj == 0) return 0;
  if (!jc_ref_is_compressed()) return obj;
  pthread_mutex_lock(&g_cref_lock);
  if (g_cref_free < 0) {
    if (g_cref_used >= g_cref_cap && !cref_grow_locked(g_cref_used + 1)) {
      pthread_mutex_unlock(&g_cref_lock);
      return 0;
    }
  }
  int32_t idx = g_cref_free;
  if (idx >= 0) {
    g_cref_free = g_cref_slots[idx].next_free;
  } else {
    idx = g_cref_used;
    if (idx >= g_cref_cap) {
      pthread_mutex_unlock(&g_cref_lock);
      return 0;
    }
  }
  if (idx + 1 > g_cref_used) g_cref_used = idx + 1;
  g_cref_slots[idx].obj = obj;
  g_cref_slots[idx].refs = 1;
  g_cref_slots[idx].next_free = -1;
  g_cref_live++;
  pthread_mutex_unlock(&g_cref_lock);
  return (int64_t)(idx + 1);
}

int64_t jc_ref_decompress(int64_t ref) {
  if (ref == 0) return 0;
  if (!jc_ref_is_compressed()) return ref;
  if (ref < 0 || ref > INT32_MAX) return 0;
  int32_t idx = (int32_t)ref - 1;
  pthread_mutex_lock(&g_cref_lock);
  int64_t obj = 0;
  if (idx >= 0 && idx < g_cref_used && g_cref_slots != NULL) {
    obj = g_cref_slots[idx].obj;
  }
  pthread_mutex_unlock(&g_cref_lock);
  return obj;
}

void jc_ref_retain(int64_t ref) {
  if (ref == 0 || !jc_ref_is_compressed() || ref < 0 || ref > INT32_MAX) return;
  int32_t idx = (int32_t)ref - 1;
  pthread_mutex_lock(&g_cref_lock);
  if (idx >= 0 && idx < g_cref_used && g_cref_slots != NULL &&
      g_cref_slots[idx].obj != 0) {
    g_cref_slots[idx].refs++;
  }
  pthread_mutex_unlock(&g_cref_lock);
}

void jc_ref_release(int64_t ref) {
  if (ref == 0 || !jc_ref_is_compressed() || ref < 0 || ref > INT32_MAX) return;
  int32_t idx = (int32_t)ref - 1;
  pthread_mutex_lock(&g_cref_lock);
  if (idx >= 0 && idx < g_cref_used && g_cref_slots != NULL &&
      g_cref_slots[idx].obj != 0) {
    if (--g_cref_slots[idx].refs <= 0) {
      g_cref_slots[idx].obj = 0;
      g_cref_slots[idx].refs = 0;
      g_cref_slots[idx].next_free = g_cref_free;
      g_cref_free = idx;
      g_cref_live--;
    }
  }
  pthread_mutex_unlock(&g_cref_lock);
}

int32_t jc_ref_live_handles(void) {
  if (!jc_ref_is_compressed()) return 0;
  pthread_mutex_lock(&g_cref_lock);
  int32_t live = g_cref_live;
  pthread_mutex_unlock(&g_cref_lock);
  return live;
}

int64_t jc_ref_slot_get(const int64_t *slot, int32_t ordered) {
  if (slot == NULL) return 0;
  int64_t raw = ordered ? __atomic_load_n(slot, __ATOMIC_SEQ_CST) : *slot;
  return jc_ref_decompress(raw);
}

void jc_ref_slot_set(int64_t *slot, int64_t obj, int32_t ordered) {
  if (slot == NULL) return;
  if (!jc_ref_is_compressed()) {
    if (ordered) __atomic_store_n(slot, obj, __ATOMIC_SEQ_CST);
    else *slot = obj;
    return;
  }
  int64_t ref = jc_ref_compress(obj);
  int64_t old = ordered
      ? __atomic_exchange_n(slot, ref, __ATOMIC_SEQ_CST)
      : __atomic_exchange_n(slot, ref, __ATOMIC_RELAXED);
  jc_ref_release(old);
}

int64_t jc_ref_slot_exchange(int64_t *slot, int64_t obj) {
  if (slot == NULL) return 0;
  if (!jc_ref_is_compressed())
    return __atomic_exchange_n(slot, obj, __ATOMIC_SEQ_CST);
  int64_t ref = jc_ref_compress(obj);
  int64_t old = __atomic_exchange_n(slot, ref, __ATOMIC_SEQ_CST);
  int64_t old_obj = jc_ref_decompress(old);
  jc_ref_release(old);
  return old_obj;
}

int32_t jc_ref_slot_cas(int64_t *slot, int64_t expect, int64_t update, int64_t *old) {
  if (slot == NULL) return 0;
  if (!jc_ref_is_compressed()) {
    int64_t e = expect;
    int32_t ok = __atomic_compare_exchange_n(slot, &e, update, 0,
                                             __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    if (old != NULL) *old = e;
    return ok;
  }
  for (;;) {
    int64_t raw = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
    int64_t cur = jc_ref_decompress(raw);
    if (cur != expect) {
      if (old != NULL) *old = cur;
      return 0;
    }
    int64_t ref = jc_ref_compress(update);
    int64_t expected = raw;
    if (__atomic_compare_exchange_n(slot, &expected, ref, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
      if (old != NULL) *old = cur;
      jc_ref_release(raw);
      return 1;
    }
    jc_ref_release(ref);
  }
}
