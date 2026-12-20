/* sun.misc.Unsafe / jdk.internal.misc.Unsafe runtime support. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

enum {
  JC_U_BOOL = 0,
  JC_U_BYTE = 1,
  JC_U_SHORT = 2,
  JC_U_CHAR = 3,
  JC_U_INT = 4,
  JC_U_LONG = 5,
  JC_U_FLOAT = 6,
  JC_U_DOUBLE = 7,
  JC_U_OBJ = 8
};

static int64_t g_sun_unsafe_slot;
static int64_t g_internal_unsafe_slot;

static jc_class **g_defined_classes;
static int32_t g_defined_count;
static int32_t g_defined_cap;

static int32_t class_already_defined(jc_class *k) {
  for (int32_t i = 0; i < g_defined_count; i++) {
    if (g_defined_classes[i] == k) return 1;
  }
  return 0;
}

static void remember_defined_class(jc_class *k) {
  if (g_defined_count == g_defined_cap) {
    int32_t cap = g_defined_cap == 0 ? 16 : g_defined_cap * 2;
    jc_class **next = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)cap);
    if (next == NULL) return;
    for (int32_t i = 0; i < g_defined_count; i++) next[i] = g_defined_classes[i];
    g_defined_classes = next;
    g_defined_cap = cap;
  }
  g_defined_classes[g_defined_count++] = k;
}

static int64_t make_unsafe_singleton(const char *name, int64_t *slot) {
  int64_t existing = jc_ref_slot_get(slot, 1);
  if (existing != 0) return existing;
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_ref_slot_set(slot, (int64_t)(intptr_t)o, 1);
  return jc_ref_slot_get(slot, 1);
}

int64_t jc_unsafe_sun_getUnsafe(void) {
  jc_class *k = jc_class_for_name("java/lang/SecurityException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, "Unsafe");
  return 0;
}

int64_t jc_unsafe_internal_getUnsafe(void) {
  return make_unsafe_singleton("jdk/internal/misc/Unsafe", &g_internal_unsafe_slot);
}

int64_t jc_unsafe_theUnsafe_slot(int64_t cls) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k != NULL && k->name != NULL && strcmp(k->name, "sun/misc/Unsafe") == 0) {
    make_unsafe_singleton("sun/misc/Unsafe", &g_sun_unsafe_slot);
    return (int64_t)(intptr_t)&g_sun_unsafe_slot;
  }
  make_unsafe_singleton("jdk/internal/misc/Unsafe", &g_internal_unsafe_slot);
  return (int64_t)(intptr_t)&g_internal_unsafe_slot;
}

static void throw_unsafe(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t normalize_kind(int32_t kind, int64_t v) {
  switch (kind) {
    case JC_U_BOOL: return v != 0;
    case JC_U_BYTE: return (int64_t)(int8_t)v;
    case JC_U_SHORT: return (int64_t)(int16_t)v;
    case JC_U_CHAR: return (int64_t)(uint16_t)v;
    case JC_U_INT: return (int64_t)(int32_t)v;
    case JC_U_FLOAT: return (int64_t)(uint32_t)v;
    default: return v;
  }
}

static int32_t obj_slot(int64_t base, int64_t off) {
  if (jc_is_class_ptr(base)) return 1;
  jc_class *k = jc_class_of(base);
  if (k == NULL) return 0;
  if (k->kind == JC_KIND_ARRAY) return 0;
  if (off < 8 || (off & 7) != 0) return 0;
  if (off + 8 > (int64_t)k->size) return 0;
  return 1;
}

static char *resolve_obj(int64_t base, int64_t off, int32_t *slot,
                         int32_t is_ref, int32_t *out_static) {
  if (base == 0) jc_throw_null();
  if (jc_is_class_ptr(base)) {
    *slot = 1;
    if (out_static != NULL) *out_static = 1;
    int64_t *sp = is_ref
        ? jc_static_ref_slot_ptr((jc_class *)(intptr_t)base, (void *)(intptr_t)off)
        : jc_static_slot_ptr((jc_class *)(intptr_t)base, (void *)(intptr_t)off);
    return (char *)(sp != NULL ? sp : (int64_t *)(intptr_t)off);
  }
  if (out_static != NULL) *out_static = 0;
  *slot = obj_slot(base, off);
  return (char *)(intptr_t)base + off;
}

enum {
  JC_U_ORDER_PLAIN = 0,
  JC_U_ORDER_ACQUIRE = 1,
  JC_U_ORDER_RELEASE = 2,
  JC_U_ORDER_SEQ_CST = 3,
  JC_U_ORDER_OPAQUE = 4
};

static char *resolve_raw(int64_t addr) {
  if (addr == 0) jc_throw_null();
  return (char *)(intptr_t)addr;
}

static int64_t load_slot(char *p, int32_t kind) {
  int64_t v = 0;
  memcpy(&v, p, 8);
  return normalize_kind(kind, v);
}

static int64_t load_packed(char *p, int32_t kind) {
  switch (kind) {
    case JC_U_BOOL: {
      uint8_t v;
      memcpy(&v, p, 1);
      return v != 0;
    }
    case JC_U_BYTE: {
      int8_t v;
      memcpy(&v, p, 1);
      return v;
    }
    case JC_U_SHORT: {
      int16_t v;
      memcpy(&v, p, 2);
      return v;
    }
    case JC_U_CHAR: {
      uint16_t v;
      memcpy(&v, p, 2);
      return v;
    }
    case JC_U_INT: {
      int32_t v;
      memcpy(&v, p, 4);
      return v;
    }
    case JC_U_FLOAT: {
      uint32_t v;
      memcpy(&v, p, 4);
      return (int64_t)v;
    }
    default: {
      int64_t v;
      memcpy(&v, p, 8);
      return v;
    }
  }
}

static void store_slot(char *p, int32_t kind, int64_t v) {
  int64_t c = normalize_kind(kind, v);
  memcpy(p, &c, 8);
}

static void store_packed(char *p, int32_t kind, int64_t v) {
  switch (kind) {
    case JC_U_BOOL: {
      uint8_t x = v != 0;
      memcpy(p, &x, 1);
      break;
    }
    case JC_U_BYTE: {
      int8_t x = (int8_t)v;
      memcpy(p, &x, 1);
      break;
    }
    case JC_U_SHORT: {
      int16_t x = (int16_t)v;
      memcpy(p, &x, 2);
      break;
    }
    case JC_U_CHAR: {
      uint16_t x = (uint16_t)v;
      memcpy(p, &x, 2);
      break;
    }
    case JC_U_INT: {
      int32_t x = (int32_t)v;
      memcpy(p, &x, 4);
      break;
    }
    case JC_U_FLOAT: {
      uint32_t x = (uint32_t)v;
      memcpy(p, &x, 4);
      break;
    }
    default: {
      int64_t x = v;
      memcpy(p, &x, 8);
      break;
    }
  }
}

static int64_t load_atomic(char *p, int32_t kind, int32_t slot, int32_t order) {
  int32_t mo = order == JC_U_ORDER_SEQ_CST ? __ATOMIC_SEQ_CST
             : order == JC_U_ORDER_ACQUIRE ? __ATOMIC_ACQUIRE
             : __ATOMIC_RELAXED;
  if (slot) {
    int64_t v = __atomic_load_n((int64_t *)p, mo);
    return normalize_kind(kind, v);
  }
  switch (kind) {
    case JC_U_BOOL: return __atomic_load_n((uint8_t *)p, mo) != 0;
    case JC_U_BYTE: return (int64_t)__atomic_load_n((int8_t *)p, mo);
    case JC_U_SHORT: return (int64_t)__atomic_load_n((int16_t *)p, mo);
    case JC_U_CHAR: return (int64_t)__atomic_load_n((uint16_t *)p, mo);
    case JC_U_INT: return (int64_t)__atomic_load_n((int32_t *)p, mo);
    case JC_U_FLOAT: return (int64_t)__atomic_load_n((uint32_t *)p, mo);
    default: return __atomic_load_n((int64_t *)p, mo);
  }
}

static void store_atomic(char *p, int32_t kind, int32_t slot, int64_t v, int32_t order) {
  int32_t mo = order == JC_U_ORDER_SEQ_CST ? __ATOMIC_SEQ_CST
             : order == JC_U_ORDER_RELEASE ? __ATOMIC_RELEASE
             : __ATOMIC_RELAXED;
  if (slot) {
    int64_t c = normalize_kind(kind, v);
    __atomic_store_n((int64_t *)p, c, mo);
    return;
  }
  switch (kind) {
    case JC_U_BOOL: __atomic_store_n((uint8_t *)p, v != 0, mo); break;
    case JC_U_BYTE: __atomic_store_n((int8_t *)p, (int8_t)v, mo); break;
    case JC_U_SHORT: __atomic_store_n((int16_t *)p, (int16_t)v, mo); break;
    case JC_U_CHAR: __atomic_store_n((uint16_t *)p, (uint16_t)v, mo); break;
    case JC_U_INT: __atomic_store_n((int32_t *)p, (int32_t)v, mo); break;
    case JC_U_FLOAT: __atomic_store_n((uint32_t *)p, (uint32_t)v, mo); break;
    default: __atomic_store_n((int64_t *)p, v, mo); break;
  }
}

int64_t jc_unsafe_getObj(int64_t obj, int64_t off, int32_t kind, int32_t order) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  if (is_static && kind == JC_U_OBJ)
    return jc_ref_slot_get((const int64_t *)p, order != JC_U_ORDER_PLAIN);
  if (order == JC_U_ORDER_PLAIN)
    return slot ? load_slot(p, kind) : load_packed(p, kind);
  return load_atomic(p, kind, slot, order);
}

void jc_unsafe_putObj(int64_t obj, int64_t off, int64_t v, int32_t kind, int32_t order) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  if (is_static && kind == JC_U_OBJ) {
    jc_ref_slot_set((int64_t *)p, v, order != JC_U_ORDER_PLAIN);
    return;
  }
  if (order == JC_U_ORDER_PLAIN) {
    if (slot) store_slot(p, kind, v);
    else store_packed(p, kind, v);
    return;
  }
  store_atomic(p, kind, slot, v, order);
}

int64_t jc_unsafe_getRaw(int64_t addr, int32_t kind, int32_t order) {
  char *p = resolve_raw(addr);
  if (order == JC_U_ORDER_PLAIN) return load_packed(p, kind);
  return load_atomic(p, kind, 0, order);
}

void jc_unsafe_putRaw(int64_t addr, int64_t v, int32_t kind, int32_t order) {
  char *p = resolve_raw(addr);
  if (order == JC_U_ORDER_PLAIN) {
    store_packed(p, kind, v);
    return;
  }
  store_atomic(p, kind, 0, v, order);
}

typedef enum { ATOMIC_OK = 0 } unsafe_atomic_dummy;

static int32_t cas_packed(char *p, int32_t kind, int64_t expect, int64_t update, int64_t *old) {
  int32_t ok = 0;
  switch (kind) {
    case JC_U_BOOL: {
      uint8_t e = expect != 0, u = update != 0;
      ok = __atomic_compare_exchange_n((uint8_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = e != 0;
      break;
    }
    case JC_U_BYTE: {
      uint8_t e = (uint8_t)expect, u = (uint8_t)update;
      ok = __atomic_compare_exchange_n((uint8_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = (int64_t)(int8_t)e;
      break;
    }
    case JC_U_SHORT: {
      uint16_t e = (uint16_t)expect, u = (uint16_t)update;
      ok = __atomic_compare_exchange_n((uint16_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = (int64_t)(int16_t)e;
      break;
    }
    case JC_U_CHAR: {
      uint16_t e = (uint16_t)expect, u = (uint16_t)update;
      ok = __atomic_compare_exchange_n((uint16_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = (int64_t)e;
      break;
    }
    case JC_U_INT: {
      uint32_t e = (uint32_t)expect, u = (uint32_t)update;
      ok = __atomic_compare_exchange_n((uint32_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = (int64_t)(int32_t)e;
      break;
    }
    case JC_U_FLOAT: {
      uint32_t e = (uint32_t)expect, u = (uint32_t)update;
      ok = __atomic_compare_exchange_n((uint32_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = (int64_t)e;
      break;
    }
    default: {
      uint64_t e = (uint64_t)expect, u = (uint64_t)update;
      ok = __atomic_compare_exchange_n((uint64_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
      *old = (int64_t)e;
      break;
    }
  }
  return ok;
}

static int32_t cas_common(char *p, int32_t slot, int32_t kind, int64_t expect, int64_t update, int64_t *old, int32_t is_ref) {
  if (is_ref)
    return jc_ref_slot_cas((int64_t *)p, expect, update, old);
  if (slot) {
    int64_t e = normalize_kind(kind, expect);
    int64_t u = normalize_kind(kind, update);
    int32_t ok = __atomic_compare_exchange_n((int64_t *)p, &e, u, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    *old = normalize_kind(kind, e);
    return ok;
  }
  return cas_packed(p, kind, expect, update, old);
}

int32_t jc_unsafe_casObj(int64_t obj, int64_t off, int64_t expect, int64_t update, int32_t kind) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  int32_t is_ref = is_static && kind == JC_U_OBJ;
  int64_t old = 0;
  return cas_common(p, slot, kind, expect, update, &old, is_ref);
}

int64_t jc_unsafe_casExchangeObj(int64_t obj, int64_t off, int64_t expect, int64_t update, int32_t kind) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  int32_t is_ref = is_static && kind == JC_U_OBJ;
  int64_t old = 0;
  cas_common(p, slot, kind, expect, update, &old, is_ref);
  return old;
}

static int64_t exchange_packed(char *p, int32_t kind, int64_t v, int64_t *old) {
  switch (kind) {
    case JC_U_BOOL: {
      uint8_t x = v != 0;
      uint8_t o = __atomic_exchange_n((uint8_t *)p, x, __ATOMIC_SEQ_CST);
      *old = o != 0;
      break;
    }
    case JC_U_BYTE: {
      uint8_t x = (uint8_t)v;
      uint8_t o = __atomic_exchange_n((uint8_t *)p, x, __ATOMIC_SEQ_CST);
      *old = (int64_t)(int8_t)o;
      break;
    }
    case JC_U_SHORT: {
      uint16_t x = (uint16_t)v;
      uint16_t o = __atomic_exchange_n((uint16_t *)p, x, __ATOMIC_SEQ_CST);
      *old = (int64_t)(int16_t)o;
      break;
    }
    case JC_U_CHAR: {
      uint16_t x = (uint16_t)v;
      uint16_t o = __atomic_exchange_n((uint16_t *)p, x, __ATOMIC_SEQ_CST);
      *old = (int64_t)o;
      break;
    }
    case JC_U_INT: {
      uint32_t x = (uint32_t)v;
      uint32_t o = __atomic_exchange_n((uint32_t *)p, x, __ATOMIC_SEQ_CST);
      *old = (int64_t)(int32_t)o;
      break;
    }
    case JC_U_FLOAT: {
      uint32_t x = (uint32_t)v;
      uint32_t o = __atomic_exchange_n((uint32_t *)p, x, __ATOMIC_SEQ_CST);
      *old = (int64_t)o;
      break;
    }
    default: {
      uint64_t x = (uint64_t)v;
      uint64_t o = __atomic_exchange_n((uint64_t *)p, x, __ATOMIC_SEQ_CST);
      *old = (int64_t)o;
      break;
    }
  }
  return *old;
}

int64_t jc_unsafe_getAndSetObj(int64_t obj, int64_t off, int64_t v, int32_t kind) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  if (is_static && kind == JC_U_OBJ)
    return jc_ref_slot_exchange((int64_t *)p, v);
  int64_t old = 0;
  if (slot) {
    int64_t c = normalize_kind(kind, v);
    int64_t prev = __atomic_exchange_n((int64_t *)p, c, __ATOMIC_SEQ_CST);
    return normalize_kind(kind, prev);
  }
  return exchange_packed(p, kind, v, &old);
}

static float float_of_bits32(uint32_t u) {
  float f;
  memcpy(&f, &u, sizeof f);
  return f;
}

static uint32_t bits32_of_float(float f) {
  uint32_t u;
  memcpy(&u, &f, sizeof u);
  return u;
}

static double double_of_bits64(uint64_t u) {
  double d;
  memcpy(&d, &u, sizeof d);
  return d;
}

static uint64_t bits64_of_double(double d) {
  uint64_t u;
  memcpy(&u, &d, sizeof u);
  return u;
}

static int64_t add_value(int32_t kind, int64_t old, int64_t delta) {
  switch (kind) {
    case JC_U_BOOL: return (old != 0) != (delta != 0);
    case JC_U_BYTE: return (int64_t)(int8_t)((int8_t)old + (int8_t)delta);
    case JC_U_SHORT: return (int64_t)(int16_t)((int16_t)old + (int16_t)delta);
    case JC_U_CHAR: return (int64_t)(uint16_t)((uint16_t)old + (uint16_t)delta);
    case JC_U_INT: return (int64_t)(int32_t)((int32_t)old + (int32_t)delta);
    case JC_U_LONG: return old + delta;
    case JC_U_FLOAT: {
      float f = float_of_bits32((uint32_t)old) + float_of_bits32((uint32_t)delta);
      return (int64_t)bits32_of_float(f);
    }
    case JC_U_DOUBLE: {
      double d = double_of_bits64((uint64_t)old) + double_of_bits64((uint64_t)delta);
      return (int64_t)bits64_of_double(d);
    }
    default: return old + delta;
  }
}

int64_t jc_unsafe_getAndAddObj(int64_t obj, int64_t off, int64_t delta, int32_t kind) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  int32_t is_ref = is_static && kind == JC_U_OBJ;
  for (;;) {
    int64_t old = is_ref ? jc_ref_slot_get((const int64_t *)p, 1)
                         : load_atomic(p, kind, slot, JC_U_ORDER_OPAQUE);
    int64_t next = add_value(kind, old, delta);
    int64_t observed = 0;
    if (cas_common(p, slot, kind, old, next, &observed, is_ref)) return old;
  }
}

static int64_t bitwise_value(int32_t kind, int64_t old, int64_t v, int32_t op) {
  int64_t u;
  switch (op) {
    case 0: u = old | v; break;
    case 1: u = old & v; break;
    default: u = old ^ v; break;
  }
  return normalize_kind(kind, u);
}

int64_t jc_unsafe_bitwiseObj(int64_t obj, int64_t off, int64_t v, int32_t kind, int32_t op) {
  int32_t slot = 0, is_static = 0;
  char *p = resolve_obj(obj, off, &slot, kind == JC_U_OBJ, &is_static);
  int32_t is_ref = is_static && kind == JC_U_OBJ;
  for (;;) {
    int64_t old = is_ref ? jc_ref_slot_get((const int64_t *)p, 1)
                         : load_atomic(p, kind, slot, JC_U_ORDER_OPAQUE);
    int64_t next = bitwise_value(kind, old, v, op);
    int64_t observed = 0;
    if (cas_common(p, slot, kind, old, next, &observed, is_ref)) return old;
  }
}

int32_t jc_unsafe_shouldBeInitialized(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return jc_class_should_initialize((jc_class *)(intptr_t)cls);
}

void jc_unsafe_ensureClassInitialized(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_ensure_class((jc_class *)(intptr_t)cls);
}

static int is_array_class(jc_class *k) {
  return k != NULL && k->kind == JC_KIND_ARRAY;
}

int32_t jc_unsafe_arrayBaseOffset(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!is_array_class(k))
    throw_unsafe("java/lang/IllegalArgumentException", "not an array");
  return 16;
}

int32_t jc_unsafe_arrayIndexScale(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!is_array_class(k))
    throw_unsafe("java/lang/IllegalArgumentException", "not an array");
  const char *n = k->name != NULL ? k->name : "";
  if (n[0] == '[' && n[1] != '\0') {
    switch (n[1]) {
      case 'Z': case 'B': return 1;
      case 'C': case 'S': return 2;
      case 'I': case 'F': return 4;
      case 'J': case 'D': return 8;
      default: return 8;
    }
  }
  return 8;
}

int32_t jc_unsafe_addressSize(void) { return (int32_t)sizeof(void *); }

int32_t jc_unsafe_pageSize(void) {
#ifdef _WIN32
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  return si.dwPageSize > 0 ? (int32_t)si.dwPageSize : 4096;
#else
  long p = sysconf(_SC_PAGESIZE);
  return p > 0 ? (int32_t)p : 4096;
#endif
}

int32_t jc_unsafe_dataCacheLineFlushSize(void) {
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  return 64;
#else
  return 0;
#endif
}

int32_t jc_unsafe_isWritebackEnabled(void) {
  return jc_unsafe_dataCacheLineFlushSize() != 0;
}

int64_t jc_unsafe_dataCacheLineAlignDown(int64_t addr) {
  int64_t size = jc_unsafe_dataCacheLineFlushSize();
  if (size <= 1) return addr;
  return addr & ~(size - 1);
}

static int is_primitive_class(jc_class *k) {
  if (k == NULL || k->name == NULL) return 0;
  const char *n = k->name;
  return strcmp(n, "boolean") == 0 || strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 ||
         strcmp(n, "short") == 0 || strcmp(n, "int") == 0 || strcmp(n, "long") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0 || strcmp(n, "void") == 0;
}

int64_t jc_unsafe_allocateInstance(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY || is_primitive_class(k) || (k->flags & 2) != 0 ||
      (k->access_flags & 0x0400) != 0) {
    throw_unsafe("java/lang/InstantiationException", "class is abstract, interface or array");
    return 0;
  }
  jc_ensure_class(k);
  return (int64_t)(intptr_t)jc_alloc(k);
}

int64_t jc_unsafe_allocateUninitializedArray(int64_t cls, int32_t len) {
  if (cls == 0) jc_throw_null();
  return jc_array_newInstance(cls, len);
}

void jc_unsafe_throwException(int64_t obj) {
  if (obj == 0) jc_throw_null();
  jc_throw(obj);
}

int64_t jc_unsafe_allocateMemory(int64_t n) {
  if (n < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "size must be non-negative");
    return 0;
  }
  size_t sz = n == 0 ? 1 : (size_t)n;
  void *p = calloc(1, sz);
  if (p == NULL) {
    throw_unsafe("java/lang/OutOfMemoryError", "allocateMemory");
    return 0;
  }
  return (int64_t)(intptr_t)p;
}

int64_t jc_unsafe_reallocateMemory(int64_t p, int64_t n) {
  if (n < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "size must be non-negative");
    return 0;
  }
  size_t sz = n == 0 ? 1 : (size_t)n;
  void *q = p == 0 ? malloc(sz) : realloc((void *)(intptr_t)p, sz);
  if (q == NULL) {
    throw_unsafe("java/lang/OutOfMemoryError", "reallocateMemory");
    return 0;
  }
  return (int64_t)(intptr_t)q;
}

void jc_unsafe_freeMemory(int64_t p) {
  if (p != 0) free((void *)(intptr_t)p);
}

void jc_unsafe_setMemoryObj(int64_t obj, int64_t off, int64_t len, int32_t val) {
  if (len < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "negative length");
    return;
  }
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot, 0, NULL);
  memset(p, val, (size_t)len);
}

void jc_unsafe_setMemoryRaw(int64_t addr, int64_t len, int32_t val) {
  if (len < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "negative length");
    return;
  }
  char *p = resolve_raw(addr);
  memset(p, val, (size_t)len);
}

void jc_unsafe_copyMemoryObj(int64_t src, int64_t src_off, int64_t dst, int64_t dst_off, int64_t len) {
  if (len < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "negative length");
    return;
  }
  int32_t s1 = 0, s2 = 0;
  char *ps = resolve_obj(src, src_off, &s1, 0, NULL);
  char *pd = resolve_obj(dst, dst_off, &s2, 0, NULL);
  memmove(pd, ps, (size_t)len);
}

void jc_unsafe_copyMemoryRaw(int64_t src, int64_t dst, int64_t len) {
  if (len < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "negative length");
    return;
  }
  memmove(resolve_raw(dst), resolve_raw(src), (size_t)len);
}

static int32_t check_swap_args(int64_t len, int64_t elem) {
  if (len < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "negative length");
    return 0;
  }
  if (elem != 2 && elem != 4 && elem != 8) {
    throw_unsafe("java/lang/IllegalArgumentException", "unsupported element size");
    return 0;
  }
  if (len % elem != 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "length must be a multiple of element size");
    return 0;
  }
  return 1;
}

static void swap_copy(char *dst, const char *src, int64_t len, int64_t elem) {
  if (len == 0) return;
  char *tmp = (char *)GC_MALLOC((size_t)len);
  if (tmp == NULL) {
    throw_unsafe("java/lang/OutOfMemoryError", "copySwapMemory");
    return;
  }
  for (int64_t base = 0; base < len; base += elem) {
    for (int64_t i = 0; i < elem; i++) {
      tmp[base + i] = src[base + (elem - 1 - i)];
    }
  }
  memmove(dst, tmp, (size_t)len);
}

void jc_unsafe_copySwapMemoryObj(int64_t src, int64_t src_off, int64_t dst, int64_t dst_off,
                                 int64_t len, int64_t elem) {
  if (!check_swap_args(len, elem)) return;
  if (len == 0) return;
  int32_t s1 = 0, s2 = 0;
  char *ps = resolve_obj(src, src_off, &s1, 0, NULL);
  char *pd = resolve_obj(dst, dst_off, &s2, 0, NULL);
  swap_copy(pd, ps, len, elem);
}

void jc_unsafe_copySwapMemoryRaw(int64_t src, int64_t dst, int64_t len, int64_t elem) {
  if (!check_swap_args(len, elem)) return;
  if (len == 0) return;
  swap_copy(resolve_raw(dst), resolve_raw(src), len, elem);
}

static char *unsafe_to_utf8(int64_t s) {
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

static uint16_t be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

typedef struct {
  uint8_t tag;
  const uint8_t *utf8;
  int32_t utflen;
  uint16_t a;
  uint16_t b;
} cf_cp_entry;

typedef struct {
  const uint8_t *data;
  int32_t len;
  int32_t pos;
} cf_reader;

static int32_t rd_u1(cf_reader *r, uint8_t *out) {
  if (r->pos < 0 || r->pos >= r->len) return 0;
  *out = r->data[r->pos++];
  return 1;
}

static int32_t rd_u2(cf_reader *r, uint16_t *out) {
  if (r->pos < 0 || r->len - r->pos < 2) return 0;
  *out = (uint16_t)(((uint16_t)r->data[r->pos] << 8) | r->data[r->pos + 1]);
  r->pos += 2;
  return 1;
}

static int32_t rd_u4(cf_reader *r, uint32_t *out) {
  if (r->pos < 0 || r->len - r->pos < 4) return 0;
  *out = be32(r->data + r->pos);
  r->pos += 4;
  return 1;
}

static int32_t cp_utf8_ok(const cf_cp_entry *cp, int32_t count, uint16_t idx) {
  return idx > 0 && (int32_t)idx < count && cp[idx].tag == 1;
}

static int32_t cp_tag_ok(const cf_cp_entry *cp, int32_t count, uint16_t idx, uint8_t tag) {
  return idx > 0 && (int32_t)idx < count && cp[idx].tag == tag;
}

static int32_t skip_attributes(cf_reader *r, const cf_cp_entry *cp, int32_t count) {
  uint16_t n = 0;
  if (!rd_u2(r, &n)) return 0;
  for (uint16_t i = 0; i < n; i++) {
    uint16_t name = 0;
    uint32_t alen = 0;
    if (!rd_u2(r, &name) || !cp_utf8_ok(cp, count, name)) return 0;
    if (!rd_u4(r, &alen)) return 0;
    if (alen > (uint32_t)(r->len - r->pos)) return 0;
    r->pos += (int32_t)alen;
  }
  return 1;
}

/* Parse a class file's this_class name and validate its structure. Returns
 * non-zero on success; on failure writes a diagnostic into err. */
static int32_t parse_class_file(const uint8_t *data, int32_t len, char *out, size_t outcap,
                                char *err, size_t errcap) {
  if (len < 10) {
    if (errcap) snprintf(err, errcap, "Truncated class file");
    return 0;
  }
  uint32_t magic = be32(data);
  if (magic != 0xCAFEBABEu) {
    if (errcap) snprintf(err, errcap, "Incompatible magic value %u", magic);
    return 0;
  }
  cf_reader r = {data, len, 4};
  uint16_t minor = 0, major = 0, cp_count = 0;
  if (!rd_u2(&r, &minor) || !rd_u2(&r, &major) || !rd_u2(&r, &cp_count) || cp_count == 0) {
    if (errcap) snprintf(err, errcap, "Truncated class file");
    return 0;
  }
  if (major < 45 || major > 69) {
    if (errcap) snprintf(err, errcap, "Unsupported class file major version %u", major);
    return 0;
  }
  if (minor != 0 && minor != 0xFFFF) {
    if (errcap) snprintf(err, errcap, "Unsupported class file minor version %u", minor);
    return 0;
  }
  cf_cp_entry *cp = (cf_cp_entry *)calloc((size_t)cp_count, sizeof(cf_cp_entry));
  if (cp == NULL) {
    if (errcap) snprintf(err, errcap, "Out of memory");
    return 0;
  }
  int32_t ok = 1;
  for (int32_t i = 1; i < (int32_t)cp_count && ok; i++) {
    uint8_t tag = 0;
    if (!rd_u1(&r, &tag)) { ok = 0; break; }
    cp[i].tag = tag;
    switch (tag) {
      case 1: {
        uint16_t n = 0;
        if (!rd_u2(&r, &n) || r.len - r.pos < (int32_t)n) { ok = 0; break; }
        cp[i].utf8 = data + r.pos;
        cp[i].utflen = (int32_t)n;
        r.pos += (int32_t)n;
        break;
      }
      case 3: case 4: {
        uint32_t ignored = 0;
        if (!rd_u4(&r, &ignored)) ok = 0;
        break;
      }
      case 5: case 6: {
        uint32_t hi = 0, lo = 0;
        if (!rd_u4(&r, &hi) || !rd_u4(&r, &lo) || i + 1 >= (int32_t)cp_count) { ok = 0; break; }
        i++;
        cp[i].tag = 0;
        break;
      }
      case 7: case 8: case 16: case 19: case 20: {
        uint16_t idx = 0;
        if (!rd_u2(&r, &idx)) ok = 0;
        cp[i].a = idx;
        break;
      }
      case 9: case 10: case 11: case 12: case 17: case 18: {
        uint16_t a = 0, b = 0;
        if (!rd_u2(&r, &a) || !rd_u2(&r, &b)) ok = 0;
        cp[i].a = a;
        cp[i].b = b;
        break;
      }
      case 15: {
        uint8_t kind = 0;
        uint16_t ref = 0;
        if (!rd_u1(&r, &kind) || !rd_u2(&r, &ref)) ok = 0;
        cp[i].a = kind;
        cp[i].b = ref;
        break;
      }
      default:
        ok = 0;
        break;
    }
  }
  if (!ok) {
    if (errcap) snprintf(err, errcap, "Truncated or malformed class file");
    free(cp);
    return 0;
  }
  for (int32_t i = 1; i < (int32_t)cp_count && ok; i++) {
    cf_cp_entry *e = &cp[i];
    switch (e->tag) {
      case 0: case 1: case 3: case 4: case 5: case 6:
        break;
      case 7: case 8: case 16: case 19: case 20:
        if (!cp_utf8_ok(cp, cp_count, e->a)) ok = 0;
        break;
      case 9: case 10: case 11:
        if (!cp_tag_ok(cp, cp_count, e->a, 7) ||
            !cp_tag_ok(cp, cp_count, e->b, 12)) ok = 0;
        break;
      case 12:
        if (!cp_utf8_ok(cp, cp_count, e->a) ||
            !cp_utf8_ok(cp, cp_count, e->b)) ok = 0;
        break;
      case 15:
        if (e->a < 1 || e->a > 9 ||
            (cp_tag_ok(cp, cp_count, e->b, 9) == 0 &&
             cp_tag_ok(cp, cp_count, e->b, 10) == 0 &&
             cp_tag_ok(cp, cp_count, e->b, 11) == 0)) ok = 0;
        break;
      case 17: case 18:
        if (!cp_tag_ok(cp, cp_count, e->b, 12)) ok = 0;
        break;
      default:
        ok = 0;
        break;
    }
  }
  if (!ok) {
    if (errcap) snprintf(err, errcap, "Malformed constant pool");
    free(cp);
    return 0;
  }
  uint16_t access = 0, this_class = 0, super_class = 0, iface_count = 0;
  if (!rd_u2(&r, &access) || !rd_u2(&r, &this_class) || !rd_u2(&r, &super_class) ||
      !rd_u2(&r, &iface_count) || !cp_tag_ok(cp, cp_count, this_class, 7) ||
      (super_class != 0 && !cp_tag_ok(cp, cp_count, super_class, 7))) {
    if (errcap) snprintf(err, errcap, "Malformed class header");
    free(cp);
    return 0;
  }
  (void)access;
  for (uint16_t i = 0; i < iface_count && ok; i++) {
    uint16_t iface = 0;
    if (!rd_u2(&r, &iface) || !cp_tag_ok(cp, cp_count, iface, 7)) ok = 0;
  }
  for (int32_t kind = 0; kind < 2 && ok; kind++) {
    uint16_t count = 0;
    if (!rd_u2(&r, &count)) { ok = 0; break; }
    for (uint16_t i = 0; i < count && ok; i++) {
      uint16_t flags = 0, name = 0, desc = 0;
      if (!rd_u2(&r, &flags) || !rd_u2(&r, &name) || !rd_u2(&r, &desc) ||
          !cp_utf8_ok(cp, cp_count, name) || !cp_utf8_ok(cp, cp_count, desc)) { ok = 0; break; }
      (void)flags;
      if (!skip_attributes(&r, cp, cp_count)) ok = 0;
    }
  }
  if (ok && !skip_attributes(&r, cp, cp_count)) ok = 0;
  if (ok && r.pos != r.len) ok = 0;
  if (!ok) {
    if (errcap) snprintf(err, errcap, "Malformed class file structure");
    free(cp);
    return 0;
  }
  cf_cp_entry *ce = &cp[this_class];
  if (!cp_utf8_ok(cp, cp_count, ce->a)) {
    if (errcap) snprintf(err, errcap, "Invalid class name");
    free(cp);
    return 0;
  }
  cf_cp_entry *ne = &cp[ce->a];
  if (ne->utflen <= 0) {
    if (errcap) snprintf(err, errcap, "Invalid class name");
    free(cp);
    return 0;
  }
  size_t n = (size_t)ne->utflen;
  if (n >= outcap) n = outcap - 1;
  memcpy(out, ne->utf8, n);
  out[n] = '\0';
  free(cp);
  return 1;
}

static uint64_t fnv1a64(const uint8_t *data, int32_t len) {
  uint64_t h = 14695981039346656037ULL;
  for (int32_t i = 0; i < len; i++) {
    h ^= (uint64_t)data[i];
    h *= 1099511628211ULL;
  }
  return h;
}

jc_class *jc_validate_class_bytes(int64_t name, int64_t bytes, int32_t off, int32_t len) {
  if (bytes == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)bytes;
  if (off < 0 || len < 0 || (int64_t)off + (int64_t)len > (int64_t)a->length)
    jc_throw_aioobe();
  const uint8_t *data = (const uint8_t *)a->data + off;
  char actual[512];
  char err[160];
  actual[0] = '\0';
  err[0] = '\0';
  if (!parse_class_file(data, len, actual, sizeof actual, err, sizeof err)) {
    throw_unsafe("java/lang/ClassFormatError", err[0] ? err : "invalid class file");
    return NULL;
  }
  char requested[512];
  requested[0] = '\0';
  if (name != 0) {
    char *s = unsafe_to_utf8(name);
    size_t n = strlen(s);
    if (n >= sizeof requested) n = sizeof requested - 1;
    for (size_t i = 0; i < n; i++) requested[i] = s[i] == '.' ? '/' : s[i];
    requested[n] = '\0';
  }
  if (requested[0] != '\0' && strcmp(requested, actual) != 0) {
    char msg[1200];
    char dotted[512];
    size_t rn = strlen(requested);
    for (size_t i = 0; i <= rn && i < sizeof dotted; i++) dotted[i] = requested[i] == '/' ? '.' : requested[i];
    snprintf(msg, sizeof msg, "%s (wrong name: %s)", dotted, actual);
    throw_unsafe("java/lang/NoClassDefFoundError", msg);
    return NULL;
  }
  jc_class *k = jc_class_for_name(actual);
  if (k != NULL && !jc_dynamic_is_class(k) && k->class_hash != 0 &&
      fnv1a64(data, len) == k->class_hash) {
    return k;
  }
  /* Not a compiled-image class: the caller will define it from these bytes
     with the runtime class-file parser and interpreter. */
  return NULL;
}

int64_t jc_unsafe_defineClass(int64_t name, int64_t bytes, int32_t off, int32_t len,
                              int64_t loader, int64_t pd) {
  (void)pd;
  int64_t transformed = 0;
#ifdef JC_DEBUG
  if (jc_instrument_has_transformers() || jc_jvmti_has_class_hook()) {
#else
  if (jc_instrument_has_transformers()) {
#endif
    int32_t tlen = 0;
    transformed = jc_instrument_transform_array(loader, name, bytes, off, len, &tlen);
    if (transformed != 0) {
      bytes = transformed;
      off = 0;
      len = tlen;
    }
  }
  jc_class *k = jc_validate_class_bytes(name, bytes, off, len);
  if (k == NULL) {
    k = transformed != 0
            ? jc_dynamic_define_from_transformed_bytes(loader, name, bytes, off, len)
            : jc_dynamic_define_from_bytes(loader, name, bytes, off, len);
    if (k == NULL) return 0;
    if (class_already_defined(k)) {
      char msg[600];
      snprintf(msg, sizeof msg,
               "attempted duplicate class definition for %s", k->name);
      throw_unsafe("java/lang/LinkageError", msg);
      return 0;
    }
    remember_defined_class(k);
    return (int64_t)(intptr_t)k;
  }
  if (class_already_defined(k)) {
    char msg[600];
    snprintf(msg, sizeof msg,
             "attempted duplicate class definition for %s", k->name);
    throw_unsafe("java/lang/LinkageError", msg);
    return 0;
  }
  remember_defined_class(k);
  return (int64_t)(intptr_t)k;
}

int64_t jc_unsafe_getUncompressedObject(int64_t addr) {
  return addr;
}

int32_t jc_unsafe_getLoadAverage(int64_t arr, int32_t len) {
  if (len < 0 || len > 3) {
    jc_throw_class(jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException"), NULL);
    return 0;
  }
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len > a->length) {
    jc_throw_class(jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException"), NULL);
    return 0;
  }
  if (len == 0) return 0;
#ifdef _WIN32
  return -1;
#else
  double vals[3];
  int n = getloadavg(vals, len);
  if (n < 0) return -1;
  if (n > len) n = len;
  for (int i = 0; i < n; i++) {
    int64_t bits = 0;
    memcpy(&bits, &vals[i], sizeof bits);
    jc_arr_store(a, i, bits, JC_EL_DOUBLE);
  }
  return n;
#endif
}

void jc_unsafe_loadFence(void) { __atomic_thread_fence(__ATOMIC_ACQUIRE); }
void jc_unsafe_storeFence(void) { __atomic_thread_fence(__ATOMIC_RELEASE); }
void jc_unsafe_fullFence(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }

int32_t jc_unsafe_neg1(void) { return -1; }

static uint64_t swap_bytes(uint64_t v, int32_t width) {
  switch (width) {
    case 2: return (uint64_t)(uint16_t)((v >> 8) | (v << 8));
    case 4: return (uint32_t)(((v & 0xff) << 24) | ((v & 0xff00) << 8) |
                              ((v >> 8) & 0xff00) | ((v >> 24) & 0xff));
    case 8: {
      uint64_t x = v;
      x = ((x & 0x00ff00ff00ff00ffULL) << 8) | ((x >> 8) & 0x00ff00ff00ff00ffULL);
      x = ((x & 0x0000ffff0000ffffULL) << 16) | ((x >> 16) & 0x0000ffff0000ffffULL);
      return (x << 32) | (x >> 32);
    }
    default: return v;
  }
}

static int32_t kind_width(int32_t kind) {
  switch (kind) {
    case JC_U_BOOL: case JC_U_BYTE: return 1;
    case JC_U_SHORT: case JC_U_CHAR: return 2;
    case JC_U_INT: case JC_U_FLOAT: return 4;
    default: return 8;
  }
}

int64_t jc_unsafe_getUnaligned(int64_t obj, int64_t off, int32_t be, int32_t kind) {
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot, 0, NULL);
  int64_t v = load_packed(p, kind);
  if (be) {
    int32_t width = kind_width(kind);
    if (width > 1) v = (int64_t)swap_bytes((uint64_t)v, width);
    return normalize_kind(kind, v);
  }
  return normalize_kind(kind, v);
}

void jc_unsafe_putUnaligned(int64_t obj, int64_t off, int64_t v, int32_t be, int32_t kind) {
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot, 0, NULL);
  if (be) v = (int64_t)swap_bytes((uint64_t)v, kind_width(kind));
  store_packed(p, kind, v);
}
