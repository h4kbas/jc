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

static int64_t make_unsafe_singleton(const char *name, int64_t *slot) {
  if (*slot != 0) return *slot;
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *slot = (int64_t)(intptr_t)o;
  return *slot;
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

static char *resolve_obj(int64_t base, int64_t off, int32_t *slot) {
  if (base == 0) jc_throw_null();
  if (jc_is_class_ptr(base)) {
    *slot = 1;
    return (char *)(intptr_t)off;
  }
  *slot = obj_slot(base, off);
  return (char *)(intptr_t)base + off;
}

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

int64_t jc_unsafe_getObj(int64_t obj, int64_t off, int32_t kind) {
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  return slot ? load_slot(p, kind) : load_packed(p, kind);
}

void jc_unsafe_putObj(int64_t obj, int64_t off, int64_t v, int32_t kind) {
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  if (slot) store_slot(p, kind, v);
  else store_packed(p, kind, v);
}

int64_t jc_unsafe_getRaw(int64_t addr, int32_t kind) {
  return load_packed(resolve_raw(addr), kind);
}

void jc_unsafe_putRaw(int64_t addr, int64_t v, int32_t kind) {
  store_packed(resolve_raw(addr), kind, v);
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

static int32_t cas_common(char *p, int32_t slot, int32_t kind, int64_t expect, int64_t update, int64_t *old) {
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
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  char *target = p;
  int64_t old = 0;
  return cas_common(target, slot, kind, expect, update, &old);
}

int64_t jc_unsafe_casExchangeObj(int64_t obj, int64_t off, int64_t expect, int64_t update, int32_t kind) {
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  int64_t old = 0;
  cas_common(p, slot, kind, expect, update, &old);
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
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  int64_t old = 0;
  if (slot) {
    old = load_slot(p, kind);
    int64_t c = normalize_kind(kind, v);
    __atomic_exchange_n((int64_t *)p, c, __ATOMIC_SEQ_CST);
    return old;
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
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  for (;;) {
    int64_t old = slot ? load_slot(p, kind) : load_packed(p, kind);
    int64_t next = add_value(kind, old, delta);
    int64_t observed = 0;
    if (cas_common(p, slot, kind, old, next, &observed)) return old;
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
  int32_t slot = 0;
  char *p = resolve_obj(obj, off, &slot);
  for (;;) {
    int64_t old = slot ? load_slot(p, kind) : load_packed(p, kind);
    int64_t next = bitwise_value(kind, old, v, op);
    int64_t observed = 0;
    if (cas_common(p, slot, kind, old, next, &observed)) return old;
  }
}

int64_t jc_unsafe_objectFieldOffsetName(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t field = jc_reflect_getField(cls, name);
  return jc_unsafe_objectFieldOffset(field);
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

int32_t jc_unsafe_dataCacheLineFlushSize(void) { return 64; }

int64_t jc_unsafe_dataCacheLineAlignDown(int64_t addr) {
  int64_t size = jc_unsafe_dataCacheLineFlushSize();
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
  if (k->kind == JC_KIND_ARRAY || is_primitive_class(k) || (k->flags & 2) != 0) {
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
  char *p = resolve_obj(obj, off, &slot);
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
  char *ps = resolve_obj(src, src_off, &s1);
  char *pd = resolve_obj(dst, dst_off, &s2);
  memmove(pd, ps, (size_t)len);
}

void jc_unsafe_copyMemoryRaw(int64_t src, int64_t dst, int64_t len) {
  if (len < 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "negative length");
    return;
  }
  memmove(resolve_raw(dst), resolve_raw(src), (size_t)len);
}

static void swap_copy(char *dst, const char *src, int64_t len, int64_t elem) {
  if (elem != 1 && elem != 2 && elem != 4 && elem != 8) {
    throw_unsafe("java/lang/IllegalArgumentException", "unsupported element size");
    return;
  }
  if (len < 0 || (len % elem) != 0) {
    throw_unsafe("java/lang/IllegalArgumentException", "length must be a multiple of element size");
    return;
  }
  for (int64_t base = 0; base < len; base += elem) {
    for (int64_t i = 0; i < elem; i++) {
      dst[base + i] = src[base + (elem - 1 - i)];
    }
  }
}

void jc_unsafe_copySwapMemoryObj(int64_t src, int64_t src_off, int64_t dst, int64_t dst_off,
                                 int64_t len, int64_t elem) {
  int32_t s1 = 0, s2 = 0;
  char *ps = resolve_obj(src, src_off, &s1);
  char *pd = resolve_obj(dst, dst_off, &s2);
  swap_copy(pd, ps, len, elem);
}

void jc_unsafe_copySwapMemoryRaw(int64_t src, int64_t dst, int64_t len, int64_t elem) {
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

/* Parse a class file's internal this_class name. Returns NULL on malformed
 * input. buf must be at least 512 bytes and outcap > 0. */
static char *class_name_from_bytes(const uint8_t *data, int32_t len, char *out, size_t outcap) {
  if (len < 10 || be32(data) != 0xCAFEBABEu) return NULL;
  int32_t pos = 8;
  int32_t cp_count = be16(data + pos);
  pos += 2;
  const char **strs = (const char **)calloc((size_t)cp_count, sizeof(const char *));
  int32_t *lens = (int32_t *)calloc((size_t)cp_count, sizeof(int32_t));
  if (!strs || !lens) {
    free(strs); free(lens);
    return NULL;
  }
  for (int32_t i = 1; i < cp_count; i++) {
    if (pos >= len) { free(strs); free(lens); return NULL; }
    uint8_t tag = data[pos++];
    switch (tag) {
      case 1: {
        if (pos + 2 > len) { free(strs); free(lens); return NULL; }
        int32_t n = be16(data + pos);
        pos += 2;
        if (pos + n > len) { free(strs); free(lens); return NULL; }
        strs[i] = (const char *)(data + pos);
        lens[i] = n;
        pos += n;
        break;
      }
      case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18:
        pos += 4; break;
      case 5: case 6:
        pos += 8; i++; break;
      case 7: {
        if (pos + 2 > len) { free(strs); free(lens); return NULL; }
        int32_t ni = be16(data + pos);
        /* temporarily stash the class name_index in lens[i] */
        lens[i] = ni;
        pos += 2;
        break;
      }
      case 8: case 16: case 19: case 20:
        pos += 2; break;
      case 15:
        pos += 3; break;
      default:
        free(strs); free(lens); return NULL;
    }
  }
  if (pos + 6 > len) { free(strs); free(lens); return NULL; }
  int32_t this_class = be16(data + pos + 2);
  if (this_class <= 0 || this_class >= cp_count || lens[this_class] <= 0) {
    free(strs); free(lens);
    return NULL;
  }
  int32_t name_index = lens[this_class];
  if (name_index >= cp_count || strs[name_index] == NULL) {
    free(strs); free(lens);
    return NULL;
  }
  int32_t n = lens[name_index];
  if (n < 0) n = 0;
  if ((size_t)n >= outcap) n = (int32_t)(outcap - 1);
  memcpy(out, strs[name_index], (size_t)n);
  out[n] = '\0';
  free(strs); free(lens);
  return out;
}

int64_t jc_unsafe_defineClass(int64_t name, int64_t bytes, int32_t off, int32_t len,
                              int64_t loader, int64_t pd) {
  (void)loader;
  (void)pd;
  if (bytes == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)bytes;
  if (off < 0 || len < 0 || (int64_t)off + (int64_t)len > (int64_t)a->length)
    jc_throw_aioobe();
  const uint8_t *data = (const uint8_t *)a->data + off;
  char internal[512];
  internal[0] = '\0';
  if (name != 0) {
    char *s = unsafe_to_utf8(name);
    size_t n = strlen(s);
    if (n >= sizeof internal) n = sizeof internal - 1;
    for (size_t i = 0; i < n; i++) internal[i] = s[i] == '.' ? '/' : s[i];
    internal[n] = '\0';
  } else if (class_name_from_bytes(data, len, internal, sizeof internal) == NULL) {
    throw_unsafe("java/lang/UnsupportedOperationException", "defineClass: invalid class file");
    return 0;
  }
  jc_class *k = jc_class_for_name(internal);
  if (k != NULL) return (int64_t)(intptr_t)k;
  char msg[600];
  snprintf(msg, sizeof msg,
           "defineClass: class %s is not part of this native image", internal);
  throw_unsafe("java/lang/UnsupportedOperationException", msg);
  return 0;
}

int64_t jc_unsafe_getUncompressedObject(int64_t addr) {
  return addr;
}

int32_t jc_unsafe_getLoadAverage(int64_t arr, int32_t len) {
  (void)arr;
  (void)len;
  return -1;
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
  char *p = resolve_obj(obj, off, &slot);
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
  char *p = resolve_obj(obj, off, &slot);
  if (be) v = (int64_t)swap_bytes((uint64_t)v, kind_width(kind));
  store_packed(p, kind, v);
}
