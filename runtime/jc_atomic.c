/* Atomic adders, accumulators, reference pairs, field updaters and VarHandles. */
#include "jc.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

static void atomic_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static char *atomic_to_utf8(int64_t s) {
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

static double atomic_bits_d(int64_t bits) {
  double d;
  uint64_t u = (uint64_t)bits;
  memcpy(&d, &u, 8);
  return d;
}

static int64_t atomic_d_bits(double d) {
  uint64_t u;
  memcpy(&u, &d, 8);
  return (int64_t)u;
}

static float atomic_bits_f(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  return f;
}

static int64_t atomic_f_bits(float f) {
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

/* --------------------------------------------------------------- adders */

static int64_t adder_slot(int64_t o) {
  if (o == 0) jc_throw_null();
  return o + 8;
}

void jc_longadder_add(int64_t o, int64_t x) {
  if (o == 0) jc_throw_null();
  __atomic_add_fetch((int64_t *)(intptr_t)(o + 8), x, __ATOMIC_SEQ_CST);
}

void jc_longadder_increment(int64_t o) { jc_longadder_add(o, 1); }
void jc_longadder_decrement(int64_t o) { jc_longadder_add(o, -1); }

int64_t jc_longadder_sum(int64_t o) {
  if (o == 0) jc_throw_null();
  return __atomic_load_n((int64_t *)(intptr_t)(o + 8), __ATOMIC_SEQ_CST);
}

void jc_longadder_reset(int64_t o) {
  if (o == 0) jc_throw_null();
  __atomic_store_n((int64_t *)(intptr_t)(o + 8), 0, __ATOMIC_SEQ_CST);
}

int64_t jc_longadder_sumThenReset(int64_t o) {
  if (o == 0) jc_throw_null();
  return __atomic_exchange_n((int64_t *)(intptr_t)(o + 8), 0, __ATOMIC_SEQ_CST);
}

int32_t jc_longadder_intValue(int64_t o) { return (int32_t)jc_longadder_sum(o); }
int64_t jc_longadder_longValue(int64_t o) { return jc_longadder_sum(o); }
int64_t jc_longadder_floatValue(int64_t o) {
  return atomic_f_bits((float)jc_longadder_sum(o));
}
int64_t jc_longadder_doubleValue(int64_t o) {
  return atomic_d_bits((double)jc_longadder_sum(o));
}
int64_t jc_longadder_toString(int64_t o) {
  return jc_long_to_string(jc_longadder_sum(o));
}

void jc_doubleadder_add(int64_t o, int64_t xbits) {
  if (o == 0) jc_throw_null();
  uint64_t *slot = (uint64_t *)(intptr_t)(o + 8);
  double x = atomic_bits_d(xbits);
  uint64_t old = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
  for (;;) {
    double next = atomic_bits_d((int64_t)old) + x;
    uint64_t upd = (uint64_t)atomic_d_bits(next);
    if (__atomic_compare_exchange_n(slot, &old, upd, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return;
  }
}

int64_t jc_doubleadder_sum(int64_t o) {
  if (o == 0) jc_throw_null();
  return (int64_t)__atomic_load_n((uint64_t *)(intptr_t)(o + 8), __ATOMIC_SEQ_CST);
}

void jc_doubleadder_reset(int64_t o) {
  if (o == 0) jc_throw_null();
  __atomic_store_n((uint64_t *)(intptr_t)(o + 8), 0, __ATOMIC_SEQ_CST);
}

int64_t jc_doubleadder_sumThenReset(int64_t o) {
  if (o == 0) jc_throw_null();
  return (int64_t)__atomic_exchange_n((uint64_t *)(intptr_t)(o + 8), 0, __ATOMIC_SEQ_CST);
}

int64_t jc_doubleadder_doubleValue(int64_t o) { return jc_doubleadder_sum(o); }
int64_t jc_doubleadder_floatValue(int64_t o) {
  return atomic_f_bits((float)atomic_bits_d(jc_doubleadder_sum(o)));
}
int64_t jc_doubleadder_longValue(int64_t o) {
  return jc_d2l(jc_doubleadder_sum(o));
}
int32_t jc_doubleadder_intValue(int64_t o) {
  return (int32_t)jc_d2i(jc_doubleadder_sum(o));
}
int64_t jc_doubleadder_toString(int64_t o) {
  return jc_double_to_string(jc_doubleadder_sum(o));
}

/* --------------------------------------------------------- accumulators */

typedef struct jc_long_accum {
  int64_t fn;
  int64_t identity;
  int64_t value;
} jc_long_accum;

typedef struct jc_double_accum {
  int64_t fn;
  uint64_t identity;
  uint64_t value;
} jc_double_accum;

static jc_long_accum *long_accum_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_long_accum *a = *(jc_long_accum **)((char *)(intptr_t)o + 8);
  if (a == NULL) jc_throw_null();
  return a;
}

static jc_double_accum *double_accum_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_double_accum *a = *(jc_double_accum **)((char *)(intptr_t)o + 8);
  if (a == NULL) jc_throw_null();
  return a;
}

void jc_longaccum_init(int64_t o, int64_t fn, int64_t identity) {
  if (o == 0 || fn == 0) jc_throw_null();
  jc_long_accum *a = (jc_long_accum *)GC_MALLOC(sizeof(jc_long_accum));
  memset(a, 0, sizeof *a);
  a->fn = fn;
  a->identity = identity;
  a->value = identity;
  *(jc_long_accum **)((char *)(intptr_t)o + 8) = a;
}

void jc_longaccum_accumulate(int64_t o, int64_t x) {
  jc_long_accum *a = long_accum_of(o);
  void *fp = jc_itab_lookup(jc_class_of(a->fn),
                            jc_class_for_name("java/util/function/LongBinaryOperator"),
                            "applyAsLong", "(JJ)J");
  if (fp == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsLong");
  for (;;) {
    int64_t old = __atomic_load_n(&a->value, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))fp)(a->fn, old, x);
    if (__atomic_compare_exchange_n(&a->value, &old, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return;
  }
}

int64_t jc_longaccum_get(int64_t o) {
  jc_long_accum *a = long_accum_of(o);
  return __atomic_load_n(&a->value, __ATOMIC_SEQ_CST);
}

void jc_longaccum_reset(int64_t o) {
  jc_long_accum *a = long_accum_of(o);
  __atomic_store_n(&a->value, a->identity, __ATOMIC_SEQ_CST);
}

int64_t jc_longaccum_getThenReset(int64_t o) {
  jc_long_accum *a = long_accum_of(o);
  return __atomic_exchange_n(&a->value, a->identity, __ATOMIC_SEQ_CST);
}

int32_t jc_longaccum_intValue(int64_t o) { return (int32_t)jc_longaccum_get(o); }
int64_t jc_longaccum_longValue(int64_t o) { return jc_longaccum_get(o); }
int64_t jc_longaccum_floatValue(int64_t o) {
  return atomic_f_bits((float)jc_longaccum_get(o));
}
int64_t jc_longaccum_doubleValue(int64_t o) {
  return atomic_d_bits((double)jc_longaccum_get(o));
}
int64_t jc_longaccum_toString(int64_t o) {
  return jc_long_to_string(jc_longaccum_get(o));
}

void jc_doubleaccum_init(int64_t o, int64_t fn, int64_t identity_bits) {
  if (o == 0 || fn == 0) jc_throw_null();
  jc_double_accum *a = (jc_double_accum *)GC_MALLOC(sizeof(jc_double_accum));
  memset(a, 0, sizeof *a);
  a->fn = fn;
  a->identity = (uint64_t)identity_bits;
  a->value = (uint64_t)identity_bits;
  *(jc_double_accum **)((char *)(intptr_t)o + 8) = a;
}

void jc_doubleaccum_accumulate(int64_t o, int64_t xbits) {
  jc_double_accum *a = double_accum_of(o);
  void *fp = jc_itab_lookup(jc_class_of(a->fn),
                            jc_class_for_name("java/util/function/DoubleBinaryOperator"),
                            "applyAsDouble", "(DD)D");
  if (fp == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsDouble");
  for (;;) {
    uint64_t old = __atomic_load_n(&a->value, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))fp)(a->fn, (int64_t)old, xbits);
    uint64_t upd = (uint64_t)next;
    if (__atomic_compare_exchange_n(&a->value, &old, upd, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return;
  }
}

int64_t jc_doubleaccum_get(int64_t o) {
  jc_double_accum *a = double_accum_of(o);
  return (int64_t)__atomic_load_n(&a->value, __ATOMIC_SEQ_CST);
}

void jc_doubleaccum_reset(int64_t o) {
  jc_double_accum *a = double_accum_of(o);
  __atomic_store_n(&a->value, a->identity, __ATOMIC_SEQ_CST);
}

int64_t jc_doubleaccum_getThenReset(int64_t o) {
  jc_double_accum *a = double_accum_of(o);
  return (int64_t)__atomic_exchange_n(&a->value, a->identity, __ATOMIC_SEQ_CST);
}

int64_t jc_doubleaccum_doubleValue(int64_t o) { return jc_doubleaccum_get(o); }
int64_t jc_doubleaccum_floatValue(int64_t o) {
  return atomic_f_bits((float)atomic_bits_d(jc_doubleaccum_get(o)));
}
int64_t jc_doubleaccum_longValue(int64_t o) {
  return jc_d2l(jc_doubleaccum_get(o));
}
int32_t jc_doubleaccum_intValue(int64_t o) {
  return (int32_t)jc_d2i(jc_doubleaccum_get(o));
}
int64_t jc_doubleaccum_toString(int64_t o) {
  return jc_double_to_string(jc_doubleaccum_get(o));
}

/* ----------------------------------------- markable/stamped references */

static pthread_mutex_t g_refpair_mu = PTHREAD_MUTEX_INITIALIZER;

static int64_t refpair_ref(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int32_t refpair_flag(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  int32_t v = *(int32_t *)((char *)(intptr_t)o + 16);
  pthread_mutex_unlock(&g_refpair_mu);
  return v;
}

void jc_refpair_init(int64_t o, int64_t ref, int32_t flag) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  *(int64_t *)((char *)(intptr_t)o + 8) = ref;
  *(int32_t *)((char *)(intptr_t)o + 16) = flag ? 1 : 0;
  pthread_mutex_unlock(&g_refpair_mu);
}

void jc_refpair_init_stamp(int64_t o, int64_t ref, int32_t stamp) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  *(int64_t *)((char *)(intptr_t)o + 8) = ref;
  *(int32_t *)((char *)(intptr_t)o + 16) = stamp;
  pthread_mutex_unlock(&g_refpair_mu);
}

static void refpair_set_common(int64_t o, int64_t ref, int32_t flag) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  *(int64_t *)((char *)(intptr_t)o + 8) = ref;
  *(int32_t *)((char *)(intptr_t)o + 16) = flag;
  pthread_mutex_unlock(&g_refpair_mu);
}

void jc_refpair_set(int64_t o, int64_t ref, int32_t mark) {
  refpair_set_common(o, ref, mark ? 1 : 0);
}

void jc_refpair_set_stamp(int64_t o, int64_t ref, int32_t stamp) {
  refpair_set_common(o, ref, stamp);
}

int64_t jc_refpair_getRef(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  int64_t ref = *(int64_t *)((char *)(intptr_t)o + 8);
  pthread_mutex_unlock(&g_refpair_mu);
  return ref;
}

int64_t jc_refpair_getRefMark(int64_t o, int64_t holder) {
  if (o == 0 || holder == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)holder;
  if (a->length < 1) jc_throw_index(0, a->length);
  pthread_mutex_lock(&g_refpair_mu);
  int64_t ref = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t mark = *(int32_t *)((char *)(intptr_t)o + 16);
  ((uint8_t *)a->data)[0] = mark ? 1 : 0;
  pthread_mutex_unlock(&g_refpair_mu);
  return ref;
}

int64_t jc_refpair_getRefStamp(int64_t o, int64_t holder) {
  if (o == 0 || holder == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)holder;
  if (a->length < 1) jc_throw_index(0, a->length);
  pthread_mutex_lock(&g_refpair_mu);
  int64_t ref = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t stamp = *(int32_t *)((char *)(intptr_t)o + 16);
  ((int32_t *)a->data)[0] = stamp;
  pthread_mutex_unlock(&g_refpair_mu);
  return ref;
}

int32_t jc_refpair_isMarked(int64_t o) {
  return refpair_flag(o) != 0;
}

int32_t jc_refpair_getStamp(int64_t o) { return refpair_flag(o); }

int32_t jc_refpair_cas(int64_t o, int64_t expRef, int64_t newRef,
                       int32_t expFlag, int32_t newFlag) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  int64_t curRef = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t curFlag = *(int32_t *)((char *)(intptr_t)o + 16);
  int32_t ok = curRef == expRef && curFlag == (expFlag ? 1 : 0);
  if (ok) {
    *(int64_t *)((char *)(intptr_t)o + 8) = newRef;
    *(int32_t *)((char *)(intptr_t)o + 16) = newFlag ? 1 : 0;
  }
  pthread_mutex_unlock(&g_refpair_mu);
  return ok;
}

int32_t jc_refpair_cas_stamp(int64_t o, int64_t expRef, int64_t newRef,
                             int32_t expStamp, int32_t newStamp) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  int64_t curRef = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t curStamp = *(int32_t *)((char *)(intptr_t)o + 16);
  int32_t ok = curRef == expRef && curStamp == expStamp;
  if (ok) {
    *(int64_t *)((char *)(intptr_t)o + 8) = newRef;
    *(int32_t *)((char *)(intptr_t)o + 16) = newStamp;
  }
  pthread_mutex_unlock(&g_refpair_mu);
  return ok;
}

int32_t jc_refpair_attemptMark(int64_t o, int64_t expRef, int32_t newMark) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  int64_t curRef = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t ok = curRef == expRef;
  if (ok) *(int32_t *)((char *)(intptr_t)o + 16) = newMark ? 1 : 0;
  pthread_mutex_unlock(&g_refpair_mu);
  return ok;
}

int32_t jc_refpair_attemptStamp(int64_t o, int64_t expRef, int32_t newStamp) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_refpair_mu);
  int64_t curRef = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t ok = curRef == expRef;
  if (ok) *(int32_t *)((char *)(intptr_t)o + 16) = newStamp;
  pthread_mutex_unlock(&g_refpair_mu);
  return ok;
}

/* ---------------------------------------------------------- field updaters */

enum {
  VH_BOOL = 0,
  VH_BYTE = 1,
  VH_SHORT = 2,
  VH_CHAR = 3,
  VH_INT = 4,
  VH_LONG = 5,
  VH_FLOAT = 6,
  VH_DOUBLE = 7,
  VH_OBJ = 8
};

typedef struct jc_fieldupd {
  int32_t kind;       /* 0 int, 1 long, 2 reference */
  int32_t type;       /* VH_* */
  jc_class *target;
  jc_class *value_class;
  int64_t offset;
} jc_fieldupd;

static int64_t vh_normalize(int type, int64_t v) {
  switch (type) {
    case VH_BOOL: return v != 0;
    case VH_BYTE: return (int64_t)(int8_t)v;
    case VH_SHORT: return (int64_t)(int16_t)v;
    case VH_CHAR: return (int64_t)(uint16_t)v;
    case VH_INT: return (int64_t)(int32_t)v;
    case VH_FLOAT: return (int64_t)(uint32_t)v;
    default: return v;
  }
}

/* atomic_class_desc returns the JVM field descriptor for a runtime Class. */
static const char *atomic_class_desc(jc_class *c, char *buf, size_t n) {
  if (c == NULL || c->name == NULL) return NULL;
  const char *name = c->name;
  if (strcmp(name, "boolean") == 0) return "Z";
  if (strcmp(name, "byte") == 0) return "B";
  if (strcmp(name, "short") == 0) return "S";
  if (strcmp(name, "char") == 0) return "C";
  if (strcmp(name, "int") == 0) return "I";
  if (strcmp(name, "long") == 0) return "J";
  if (strcmp(name, "float") == 0) return "F";
  if (strcmp(name, "double") == 0) return "D";
  if (strcmp(name, "void") == 0) return "V";
  if (name[0] == '[') return name;
  snprintf(buf, n, "L%s;", name);
  return buf;
}

static int64_t fieldupd_new_common(int32_t kind, int64_t cls, int64_t name,
                                   int64_t vclass) {
  if (cls == 0 || name == 0) jc_throw_null();
  jc_class *target = (jc_class *)(intptr_t)cls;
  char *fname = atomic_to_utf8(name);
  int32_t is_static = 0, offset = 0, access = 0;
  int64_t addr = 0;
  const char *desc = NULL;
  if (!jc_reflect_field_lookup(target, fname, 0, &is_static, &offset,
                               &addr, &desc, &access)) {
    char msg[300];
    snprintf(msg, sizeof msg, "NoSuchFieldException: %s", fname);
    atomic_throw("java/lang/RuntimeException", msg);
  }
  if (kind == 0 && strcmp(desc, "I") != 0)
    atomic_throw("java/lang/IllegalArgumentException", "Must be integer type");
  if (kind == 1 && strcmp(desc, "J") != 0)
    atomic_throw("java/lang/IllegalArgumentException", "Must be long type");
  if (kind == 2) {
    jc_class *vc = (jc_class *)(intptr_t)vclass;
    if (vc == NULL)
      atomic_throw("java/lang/ClassCastException", "Field is not of the requested type");
    char expected[512];
    const char *want = atomic_class_desc(vc, expected, sizeof expected);
    if (want == NULL || strcmp(want, desc) != 0)
      atomic_throw("java/lang/ClassCastException", "Field is not of the requested type");
    if (desc[0] != 'L' && desc[0] != '[')
      atomic_throw("java/lang/IllegalArgumentException", "Must be reference type");
  }
  if (is_static)
    atomic_throw("java/lang/IllegalArgumentException", "not an instance field");
  if ((access & 0x0040) == 0)
    atomic_throw("java/lang/IllegalArgumentException", "Must be volatile type");

  jc_fieldupd *u = (jc_fieldupd *)GC_MALLOC(sizeof(jc_fieldupd));
  memset(u, 0, sizeof *u);
  u->kind = kind;
  u->type = kind == 0 ? VH_INT : (kind == 1 ? VH_LONG : VH_OBJ);
  u->target = target;
  u->value_class = (jc_class *)(intptr_t)vclass;
  u->offset = offset;
  const char *clsname = kind == 0 ? "java/util/concurrent/atomic/AtomicIntegerFieldUpdater"
                                  : (kind == 1 ? "java/util/concurrent/atomic/AtomicLongFieldUpdater"
                                               : "java/util/concurrent/atomic/AtomicReferenceFieldUpdater");
  jc_class *k = jc_class_for_name(clsname);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_fieldupd **)((char *)o + 8) = u;
  return (int64_t)(intptr_t)o;
}

int64_t jc_fieldupd_new_int(int64_t cls, int64_t name) {
  return fieldupd_new_common(0, cls, name, 0);
}
int64_t jc_fieldupd_new_long(int64_t cls, int64_t name) {
  return fieldupd_new_common(1, cls, name, 0);
}
int64_t jc_fieldupd_new_ref(int64_t cls, int64_t vcls, int64_t name) {
  return fieldupd_new_common(2, cls, name, vcls);
}

static jc_fieldupd *fieldupd_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_fieldupd *u = *(jc_fieldupd **)((char *)(intptr_t)o + 8);
  if (u == NULL) jc_throw_null();
  return u;
}

static char *fieldupd_prepare(jc_fieldupd *u, int64_t obj) {
  if (obj == 0 || (u->target != NULL && !jc_instanceof(obj, u->target)))
    jc_throw_classcast();
  return (char *)(intptr_t)obj + u->offset;
}

static void fieldupd_check_value(jc_fieldupd *u, int64_t v) {
  if (u->kind != 2 || v == 0 || u->value_class == NULL) return;
  if (!jc_instanceof(v, u->value_class)) jc_throw_classcast();
}

int64_t jc_fieldupd_get(int64_t o, int64_t obj) {
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  int64_t raw = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
  return vh_normalize(u->type, raw);
}

void jc_fieldupd_set(int64_t o, int64_t obj, int64_t v) {
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  if (u->kind == 2) fieldupd_check_value(u, v);
  int64_t nv = vh_normalize(u->type, v);
  __atomic_store_n((int64_t *)p, nv, __ATOMIC_SEQ_CST);
}

int32_t jc_fieldupd_cas(int64_t o, int64_t obj, int64_t expect, int64_t update) {
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  if (u->kind == 2) fieldupd_check_value(u, update);
  int64_t e = vh_normalize(u->type, expect);
  int64_t nv = vh_normalize(u->type, update);
  return __atomic_compare_exchange_n((int64_t *)p, &e, nv, 0,
                                     __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

int64_t jc_fieldupd_getAndSet(int64_t o, int64_t obj, int64_t v) {
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  if (u->kind == 2) fieldupd_check_value(u, v);
  int64_t nv = vh_normalize(u->type, v);
  int64_t old = __atomic_exchange_n((int64_t *)p, nv, __ATOMIC_SEQ_CST);
  return vh_normalize(u->type, old);
}

static int64_t fieldupd_add_loop(jc_fieldupd *u, int64_t obj, int64_t delta,
                                 int32_t return_new) {
  char *p = fieldupd_prepare(u, obj);
  if (u->kind == 2)
    atomic_throw("java/lang/UnsupportedOperationException", "add");
  int64_t d = u->type == VH_INT ? (int64_t)(int32_t)delta : delta;
  for (;;) {
    int64_t old = vh_normalize(u->type, __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST));
    int64_t nv = u->type == VH_INT ? (int64_t)(int32_t)((int32_t)old + (int32_t)d)
                                   : old + d;
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, nv, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? nv : old;
  }
}

int64_t jc_fieldupd_getAndAdd(int64_t o, int64_t obj, int64_t delta) {
  return fieldupd_add_loop(fieldupd_of(o), obj, delta, 0);
}
int64_t jc_fieldupd_addAndGet(int64_t o, int64_t obj, int64_t delta) {
  return fieldupd_add_loop(fieldupd_of(o), obj, delta, 1);
}
int64_t jc_fieldupd_getAndIncrement(int64_t o, int64_t obj) {
  return fieldupd_add_loop(fieldupd_of(o), obj, 1, 0);
}
int64_t jc_fieldupd_getAndDecrement(int64_t o, int64_t obj) {
  return fieldupd_add_loop(fieldupd_of(o), obj, -1, 0);
}
int64_t jc_fieldupd_incrementAndGet(int64_t o, int64_t obj) {
  return fieldupd_add_loop(fieldupd_of(o), obj, 1, 1);
}
int64_t jc_fieldupd_decrementAndGet(int64_t o, int64_t obj) {
  return fieldupd_add_loop(fieldupd_of(o), obj, -1, 1);
}

/* Field updater functional update methods. */
int64_t jc_fieldupd_getAndUpdate_int(int64_t o, int64_t obj, int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/IntUnaryOperator"),
                           "applyAsInt", "(I)I");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsInt");
  for (;;) {
    int64_t old = vh_normalize(VH_INT, __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST));
    int64_t next = ((int64_t (*)(int64_t, int64_t))f)(fn, old);
    next = (int64_t)(int32_t)next;
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return old;
  }
}

int64_t jc_fieldupd_updateAndGet_int(int64_t o, int64_t obj, int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/IntUnaryOperator"),
                           "applyAsInt", "(I)I");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsInt");
  for (;;) {
    int64_t old = vh_normalize(VH_INT, __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST));
    int64_t next = ((int64_t (*)(int64_t, int64_t))f)(fn, old);
    next = (int64_t)(int32_t)next;
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return next;
  }
}

static int64_t fieldupd_accumulate_int(int64_t o, int64_t obj, int64_t x, int64_t fn,
                                       int32_t return_new) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/IntBinaryOperator"),
                           "applyAsInt", "(II)I");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsInt");
  x = (int64_t)(int32_t)x;
  for (;;) {
    int64_t old = vh_normalize(VH_INT, __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST));
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))f)(fn, old, x);
    next = (int64_t)(int32_t)next;
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? next : old;
  }
}

int64_t jc_fieldupd_getAndAccumulate_int(int64_t o, int64_t obj, int64_t x, int64_t fn) {
  return fieldupd_accumulate_int(o, obj, x, fn, 0);
}
int64_t jc_fieldupd_accumulateAndGet_int(int64_t o, int64_t obj, int64_t x, int64_t fn) {
  return fieldupd_accumulate_int(o, obj, x, fn, 1);
}

int64_t jc_fieldupd_getAndUpdate_long(int64_t o, int64_t obj, int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/LongUnaryOperator"),
                           "applyAsLong", "(J)J");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsLong");
  for (;;) {
    int64_t old = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t))f)(fn, old);
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return old;
  }
}

int64_t jc_fieldupd_updateAndGet_long(int64_t o, int64_t obj, int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/LongUnaryOperator"),
                           "applyAsLong", "(J)J");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsLong");
  for (;;) {
    int64_t old = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t))f)(fn, old);
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return next;
  }
}

static int64_t fieldupd_accumulate_long(int64_t o, int64_t obj, int64_t x, int64_t fn,
                                        int32_t return_new) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/LongBinaryOperator"),
                           "applyAsLong", "(JJ)J");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "applyAsLong");
  for (;;) {
    int64_t old = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))f)(fn, old, x);
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? next : old;
  }
}

int64_t jc_fieldupd_getAndAccumulate_long(int64_t o, int64_t obj, int64_t x, int64_t fn) {
  return fieldupd_accumulate_long(o, obj, x, fn, 0);
}
int64_t jc_fieldupd_accumulateAndGet_long(int64_t o, int64_t obj, int64_t x, int64_t fn) {
  return fieldupd_accumulate_long(o, obj, x, fn, 1);
}

int64_t jc_fieldupd_getAndUpdate_ref(int64_t o, int64_t obj, int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/UnaryOperator"),
                           "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "apply");
  for (;;) {
    int64_t old = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t))f)(fn, old);
    fieldupd_check_value(u, next);
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return old;
  }
}

int64_t jc_fieldupd_updateAndGet_ref(int64_t o, int64_t obj, int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/UnaryOperator"),
                           "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "apply");
  for (;;) {
    int64_t old = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t))f)(fn, old);
    fieldupd_check_value(u, next);
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return next;
  }
}

static int64_t fieldupd_accumulate_ref(int64_t o, int64_t obj, int64_t x, int64_t fn,
                                       int32_t return_new) {
  if (fn == 0) jc_throw_null();
  jc_fieldupd *u = fieldupd_of(o);
  char *p = fieldupd_prepare(u, obj);
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/BinaryOperator"),
                           "apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  if (f == NULL) atomic_throw("java/lang/UnsupportedOperationException", "apply");
  for (;;) {
    int64_t old = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))f)(fn, old, x);
    fieldupd_check_value(u, next);
    int64_t e = old;
    if (__atomic_compare_exchange_n((int64_t *)p, &e, next, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? next : old;
  }
}

int64_t jc_fieldupd_getAndAccumulate_ref(int64_t o, int64_t obj, int64_t x, int64_t fn) {
  return fieldupd_accumulate_ref(o, obj, x, fn, 0);
}
int64_t jc_fieldupd_accumulateAndGet_ref(int64_t o, int64_t obj, int64_t x, int64_t fn) {
  return fieldupd_accumulate_ref(o, obj, x, fn, 1);
}

static int64_t vh_array_load(char *p, int32_t type);
static void vh_array_store(char *p, int32_t type, int64_t v);
static int32_t vh_array_cas(char *p, int32_t type, int64_t expect, int64_t update);
static int64_t vh_add_value(int32_t type, int64_t old, int64_t delta);

/* --------------------------------------------- Atomic*Array wrappers */

typedef struct jc_atomic_array_state {
  int64_t arr;
  int32_t kind; /* 0 int, 1 long, 2 ref */
} jc_atomic_array_state;

static jc_atomic_array_state *aarray_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_atomic_array_state *st = *(jc_atomic_array_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static int32_t aarray_type(int32_t kind) {
  if (kind == 0) return VH_INT;
  if (kind == 1) return VH_LONG;
  return VH_OBJ;
}

void jc_aarray_init_len(int64_t o, int32_t len, int32_t kind) {
  if (o == 0) jc_throw_null();
  const char *cls = kind == 0 ? "[I" : (kind == 1 ? "[J" : "[Ljava/lang/Object;");
  int32_t esz = kind == 0 ? 4 : 8;
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(k, len, esz);
  jc_atomic_array_state *st = (jc_atomic_array_state *)GC_MALLOC(sizeof(jc_atomic_array_state));
  memset(st, 0, sizeof *st);
  st->arr = (int64_t)(intptr_t)a;
  st->kind = kind;
  *(jc_atomic_array_state **)((char *)(intptr_t)o + 8) = st;
}

void jc_aarray_init_copy(int64_t o, int64_t src, int32_t kind) {
  if (o == 0 || src == 0) jc_throw_null();
  jc_array *s = (jc_array *)(intptr_t)src;
  int32_t esz = kind == 0 ? 4 : 8;
  const char *cls = kind == 0 ? "[I" : (kind == 1 ? "[J" : "[Ljava/lang/Object;");
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(k, s->length, esz);
  if (s->length > 0) memcpy(a->data, s->data, (size_t)s->length * (size_t)esz);
  jc_atomic_array_state *st = (jc_atomic_array_state *)GC_MALLOC(sizeof(jc_atomic_array_state));
  memset(st, 0, sizeof *st);
  st->arr = (int64_t)(intptr_t)a;
  st->kind = kind;
  *(jc_atomic_array_state **)((char *)(intptr_t)o + 8) = st;
}

int32_t jc_aarray_length(int64_t o) {
  jc_atomic_array_state *st = aarray_of(o);
  return ((jc_array *)(intptr_t)st->arr)->length;
}

static char *aarray_elem(jc_atomic_array_state *st, int32_t idx, int32_t *type) {
  jc_array *a = (jc_array *)(intptr_t)st->arr;
  if (idx < 0 || idx >= a->length) jc_throw_index(idx, a->length);
  *type = aarray_type(st->kind);
  int32_t esz = st->kind == 0 ? 4 : 8;
  return a->data + (size_t)idx * (size_t)esz;
}

int64_t jc_aarray_get(int64_t o, int32_t idx, int32_t kind) {
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = VH_INT;
  char *p = aarray_elem(st, idx, &type);
  (void)kind;
  return vh_array_load(p, type);
}

void jc_aarray_set(int64_t o, int32_t idx, int64_t v, int32_t kind) {
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = VH_INT;
  char *p = aarray_elem(st, idx, &type);
  (void)kind;
  vh_array_store(p, type, v);
}

int64_t jc_aarray_getAndSet(int64_t o, int32_t idx, int64_t v, int32_t kind) {
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = VH_INT;
  char *p = aarray_elem(st, idx, &type);
  (void)kind;
  for (;;) {
    int64_t old = vh_array_load(p, type);
    if (vh_array_cas(p, type, old, v)) return old;
  }
}

int32_t jc_aarray_cas(int64_t o, int32_t idx, int64_t expect, int64_t update, int32_t kind) {
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = VH_INT;
  char *p = aarray_elem(st, idx, &type);
  (void)kind;
  return vh_array_cas(p, type, expect, update);
}

int64_t jc_aarray_compareExchange(int64_t o, int32_t idx, int64_t expect, int64_t update, int32_t kind) {
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = VH_INT;
  char *p = aarray_elem(st, idx, &type);
  (void)kind;
  for (;;) {
    int64_t old = vh_array_load(p, type);
    if (old == expect) {
      if (vh_array_cas(p, type, old, update)) return old;
      continue;
    }
    return old;
  }
}

int64_t jc_aarray_add(int64_t o, int32_t idx, int64_t delta, int32_t kind, int32_t returnNew) {
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = aarray_type(kind);
  int32_t dummy = type;
  char *p = aarray_elem(st, idx, &dummy);
  for (;;) {
    int64_t old = vh_array_load(p, type);
    int64_t next = vh_add_value(type, old, delta);
    if (vh_array_cas(p, type, old, next)) return returnNew ? next : old;
  }
}

int64_t jc_aarray_update(int64_t o, int32_t idx, int64_t fn, int32_t kind, int32_t returnNew) {
  if (fn == 0) jc_throw_null();
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = aarray_type(kind);
  int32_t dummy = type;
  char *p = aarray_elem(st, idx, &dummy);
  const char *iface = kind == 0 ? "java/util/function/IntUnaryOperator"
                                : (kind == 1 ? "java/util/function/LongUnaryOperator"
                                             : "java/util/function/UnaryOperator");
  const char *mname = kind == 0 ? "applyAsInt" : (kind == 1 ? "applyAsLong" : "apply");
  const char *mdesc = kind == 0 ? "(I)I" : (kind == 1 ? "(J)J" : "(Ljava/lang/Object;)Ljava/lang/Object;");
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name(iface), mname, mdesc);
  if (fp == NULL) atomic_throw("java/lang/UnsupportedOperationException", mname);
  for (;;) {
    int64_t old = vh_array_load(p, type);
    int64_t next = ((int64_t (*)(int64_t, int64_t))fp)(fn, old);
    if (kind == 0) next = (int64_t)(int32_t)next;
    if (vh_array_cas(p, type, old, next)) return returnNew ? next : old;
  }
}

int64_t jc_aarray_accumulate(int64_t o, int32_t idx, int64_t x, int64_t fn,
                             int32_t kind, int32_t returnNew) {
  if (fn == 0) jc_throw_null();
  jc_atomic_array_state *st = aarray_of(o);
  int32_t type = aarray_type(kind);
  int32_t dummy = type;
  char *p = aarray_elem(st, idx, &dummy);
  const char *iface = kind == 0 ? "java/util/function/IntBinaryOperator"
                                : (kind == 1 ? "java/util/function/LongBinaryOperator"
                                             : "java/util/function/BinaryOperator");
  const char *mname = kind == 0 ? "applyAsInt" : (kind == 1 ? "applyAsLong" : "apply");
  const char *mdesc = kind == 0 ? "(II)I" : (kind == 1 ? "(JJ)J" : "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name(iface), mname, mdesc);
  if (fp == NULL) atomic_throw("java/lang/UnsupportedOperationException", mname);
  for (;;) {
    int64_t old = vh_array_load(p, type);
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, old, x);
    if (kind == 0) next = (int64_t)(int32_t)next;
    if (vh_array_cas(p, type, old, next)) return returnNew ? next : old;
  }
}

int64_t jc_aarray_toString(int64_t o, int32_t kind) {
  jc_atomic_array_state *st = aarray_of(o);
  if (kind == 0) return jc_arrays_to_string_int(st->arr);
  if (kind == 1) return jc_arrays_to_string_long(st->arr);
  return jc_arrays_to_string_obj(st->arr);
}

/* ---------------------------------------------------------- VarHandle */

enum {
  VH_KIND_FIELD = 0,
  VH_KIND_STATIC = 1,
  VH_KIND_ARRAY = 2
};

typedef struct jc_varhandle {
  int32_t kind;
  int32_t type;
  int32_t elem_size;
  jc_class *cls;
  int64_t offset;
} jc_varhandle;

static int vh_type_of_desc(const char *d) {
  if (d == NULL) return VH_OBJ;
  switch (d[0]) {
    case 'Z': return VH_BOOL;
    case 'B': return VH_BYTE;
    case 'S': return VH_SHORT;
    case 'C': return VH_CHAR;
    case 'I': return VH_INT;
    case 'J': return VH_LONG;
    case 'F': return VH_FLOAT;
    case 'D': return VH_DOUBLE;
    default: return VH_OBJ;
  }
}

static int vh_type_of_class(jc_class *c) {
  if (c == NULL || c->name == NULL) return VH_OBJ;
  const char *n = c->name;
  if (strcmp(n, "boolean") == 0) return VH_BOOL;
  if (strcmp(n, "byte") == 0) return VH_BYTE;
  if (strcmp(n, "short") == 0) return VH_SHORT;
  if (strcmp(n, "char") == 0) return VH_CHAR;
  if (strcmp(n, "int") == 0) return VH_INT;
  if (strcmp(n, "long") == 0) return VH_LONG;
  if (strcmp(n, "float") == 0) return VH_FLOAT;
  if (strcmp(n, "double") == 0) return VH_DOUBLE;
  return VH_OBJ;
}

static int32_t vh_elem_size(int type) {
  switch (type) {
    case VH_BOOL: case VH_BYTE: return 1;
    case VH_SHORT: case VH_CHAR: return 2;
    case VH_INT: case VH_FLOAT: return 4;
    default: return 8;
  }
}

static int64_t vh_make(int32_t kind, int32_t type, jc_class *cls, int64_t offset) {
  jc_varhandle *h = (jc_varhandle *)GC_MALLOC(sizeof(jc_varhandle));
  memset(h, 0, sizeof *h);
  h->kind = kind;
  h->type = type;
  h->elem_size = vh_elem_size(type);
  h->cls = cls;
  h->offset = offset;
  jc_class *k = jc_class_for_name("java/lang/invoke/VarHandle");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_varhandle **)((char *)o + 8) = h;
  return (int64_t)(intptr_t)o;
}

int64_t jc_varhandle_new_field(int64_t lookup, int64_t cls, int64_t name,
                               int64_t field_type, int32_t is_static) {
  (void)lookup;
  if (cls == 0 || name == 0 || field_type == 0) jc_throw_null();
  jc_class *target = (jc_class *)(intptr_t)cls;
  char *fname = atomic_to_utf8(name);
  int32_t is_static_field = 0, offset = 0, access = 0;
  int64_t addr = 0;
  const char *desc = NULL;
  if (!jc_reflect_field_lookup(target, fname, 1, &is_static_field, &offset,
                               &addr, &desc, &access)) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s", fname);
    atomic_throw("java/lang/NoSuchFieldException", msg);
  }
  jc_class *want_class = (jc_class *)(intptr_t)field_type;
  char want_buf[512];
  const char *want_desc = atomic_class_desc(want_class, want_buf, sizeof want_buf);
  if (want_desc == NULL || strcmp(want_desc, desc) != 0) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s", fname);
    atomic_throw("java/lang/NoSuchFieldException", msg);
  }
  if ((is_static_field != 0) != (is_static != 0))
    atomic_throw("java/lang/IllegalArgumentException", "field has wrong staticness");
  int32_t type = vh_type_of_desc(desc);
  if (is_static) return vh_make(VH_KIND_STATIC, type, target, addr);
  return vh_make(VH_KIND_FIELD, type, target, offset);
}

int64_t jc_varhandle_new_array(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)array_cls;
  if (k->kind != JC_KIND_ARRAY)
    atomic_throw("java/lang/IllegalArgumentException", "not an array class");
  jc_class *comp = k->component;
  int32_t type = vh_type_of_class(comp);
  if (comp == NULL && k->name != NULL && k->name[0] == '[') {
    const char *d = k->name + 1;
    while (*d == '[') d++;
    if (*d == 'L') type = VH_OBJ;
    else type = vh_type_of_desc(d);
  }
  return vh_make(VH_KIND_ARRAY, type, k, 0);
}

int64_t jc_methodhandles_lookup(void) {
  jc_class *k = jc_class_for_name("java/lang/invoke/MethodHandles$Lookup");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  return (int64_t)(intptr_t)o;
}

/* Packed array element access. */
static int64_t vh_array_load(char *p, int32_t type) {
  switch (type) {
    case VH_BOOL: {
      uint8_t v = __atomic_load_n((uint8_t *)p, __ATOMIC_SEQ_CST);
      return v != 0;
    }
    case VH_BYTE: {
      int8_t v = __atomic_load_n((int8_t *)p, __ATOMIC_SEQ_CST);
      return (int64_t)v;
    }
    case VH_SHORT: {
      int16_t v = __atomic_load_n((int16_t *)p, __ATOMIC_SEQ_CST);
      return (int64_t)v;
    }
    case VH_CHAR: {
      uint16_t v = __atomic_load_n((uint16_t *)p, __ATOMIC_SEQ_CST);
      return (int64_t)v;
    }
    case VH_INT: {
      int32_t v = __atomic_load_n((int32_t *)p, __ATOMIC_SEQ_CST);
      return (int64_t)v;
    }
    case VH_FLOAT: {
      uint32_t v = __atomic_load_n((uint32_t *)p, __ATOMIC_SEQ_CST);
      return (int64_t)v;
    }
    default: {
      int64_t v = __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST);
      return v;
    }
  }
}

static void vh_array_store(char *p, int32_t type, int64_t v) {
  switch (type) {
    case VH_BOOL: {
      uint8_t x = v != 0;
      __atomic_store_n((uint8_t *)p, x, __ATOMIC_SEQ_CST);
      break;
    }
    case VH_BYTE: {
      int8_t x = (int8_t)v;
      __atomic_store_n((int8_t *)p, x, __ATOMIC_SEQ_CST);
      break;
    }
    case VH_SHORT: {
      int16_t x = (int16_t)v;
      __atomic_store_n((int16_t *)p, x, __ATOMIC_SEQ_CST);
      break;
    }
    case VH_CHAR: {
      uint16_t x = (uint16_t)v;
      __atomic_store_n((uint16_t *)p, x, __ATOMIC_SEQ_CST);
      break;
    }
    case VH_INT: {
      int32_t x = (int32_t)v;
      __atomic_store_n((int32_t *)p, x, __ATOMIC_SEQ_CST);
      break;
    }
    case VH_FLOAT: {
      uint32_t x = (uint32_t)v;
      __atomic_store_n((uint32_t *)p, x, __ATOMIC_SEQ_CST);
      break;
    }
    default: {
      __atomic_store_n((int64_t *)p, v, __ATOMIC_SEQ_CST);
      break;
    }
  }
}

static int32_t vh_array_cas(char *p, int32_t type, int64_t expect, int64_t update) {
  switch (type) {
    case VH_BOOL: {
      uint8_t e = expect != 0, u = update != 0;
      return __atomic_compare_exchange_n((uint8_t *)p, &e, u, 0,
                                         __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    case VH_BYTE: {
      uint8_t e = (uint8_t)expect, u = (uint8_t)update;
      return __atomic_compare_exchange_n((uint8_t *)p, &e, u, 0,
                                         __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    case VH_SHORT: {
      uint16_t e = (uint16_t)expect, u = (uint16_t)update;
      return __atomic_compare_exchange_n((uint16_t *)p, &e, u, 0,
                                         __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    case VH_CHAR: {
      uint16_t e = (uint16_t)expect, u = (uint16_t)update;
      return __atomic_compare_exchange_n((uint16_t *)p, &e, u, 0,
                                         __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    case VH_INT: case VH_FLOAT: {
      uint32_t e = (uint32_t)expect, u = (uint32_t)update;
      return __atomic_compare_exchange_n((uint32_t *)p, &e, u, 0,
                                         __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    default: {
      uint64_t e = (uint64_t)expect, u = (uint64_t)update;
      return __atomic_compare_exchange_n((uint64_t *)p, &e, u, 0,
                                         __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
  }
}

static int64_t vh_field_load(char *p, int32_t type) {
  return vh_normalize(type, __atomic_load_n((int64_t *)p, __ATOMIC_SEQ_CST));
}

static void vh_field_store(char *p, int32_t type, int64_t v) {
  __atomic_store_n((int64_t *)p, vh_normalize(type, v), __ATOMIC_SEQ_CST);
}

static int32_t vh_field_cas(char *p, int32_t type, int64_t expect, int64_t update) {
  int64_t e = vh_normalize(type, expect);
  int64_t u = vh_normalize(type, update);
  return __atomic_compare_exchange_n((int64_t *)p, &e, u, 0,
                                     __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

static int64_t vh_add_value(int32_t type, int64_t old, int64_t delta) {
  switch (type) {
    case VH_BYTE: return vh_normalize(VH_BYTE, (int8_t)old + (int8_t)delta);
    case VH_SHORT: return vh_normalize(VH_SHORT, (int16_t)old + (int16_t)delta);
    case VH_CHAR: return vh_normalize(VH_CHAR, (uint16_t)old + (uint16_t)delta);
    case VH_INT: return (int64_t)(int32_t)((int32_t)old + (int32_t)delta);
    case VH_LONG: return old + delta;
    case VH_FLOAT: {
      float a = atomic_bits_f(old), b = atomic_bits_f(delta);
      return atomic_f_bits(a + b);
    }
    case VH_DOUBLE: {
      double a = atomic_bits_d(old), b = atomic_bits_d(delta);
      return atomic_d_bits(a + b);
    }
    default:
      atomic_throw("java/lang/UnsupportedOperationException", "getAndAdd");
      return 0;
  }
}

static int64_t vh_bitwise_value(int32_t type, int64_t old, int64_t v, int32_t op) {
  int64_t u;
  switch (type) {
    case VH_BOOL: case VH_BYTE: case VH_SHORT: case VH_CHAR: case VH_INT: case VH_LONG:
      break;
    default:
      atomic_throw("java/lang/UnsupportedOperationException", "getAndBitwise");
      return 0;
  }
  switch (op) {
    case 0: u = old | v; break;
    case 1: u = old & v; break;
    default: u = old ^ v; break;
  }
  return vh_normalize(type, u);
}

static int64_t vh_box_value(int32_t type, int64_t v) {
  const char *cls;
  switch (type) {
    case VH_BOOL: cls = "java/lang/Boolean"; v = v != 0; break;
    case VH_BYTE: cls = "java/lang/Byte"; v = (int64_t)(int8_t)v; break;
    case VH_SHORT: cls = "java/lang/Short"; v = (int64_t)(int16_t)v; break;
    case VH_CHAR: cls = "java/lang/Character"; v = (int64_t)(uint16_t)v; break;
    case VH_INT: cls = "java/lang/Integer"; v = (int64_t)(int32_t)v; break;
    case VH_LONG: cls = "java/lang/Long"; break;
    case VH_FLOAT: cls = "java/lang/Float"; v = (int64_t)(uint32_t)v; break;
    case VH_DOUBLE: cls = "java/lang/Double"; break;
    default: return v;
  }
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return v;
  return jc_box(k, v);
}

/* Parse one field descriptor type starting at *pp; return its first char, with
 * reference/array types reported as 'L'. */
static char vh_next_param(const char **pp) {
  const char *p = *pp;
  char c = *p;
  if (c == '[') {
    while (*p == '[') p++;
    if (*p == 'L') {
      p++;
      while (*p && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p) {
      p++;
    }
    *pp = p;
    return 'L';
  }
  if (c == 'L') {
    p++;
    while (*p && *p != ';') p++;
    if (*p == ';') p++;
    *pp = p;
    return 'L';
  }
  if (c) p++;
  *pp = p;
  return c;
}

static jc_varhandle *vh_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_varhandle *h = *(jc_varhandle **)((char *)(intptr_t)o + 8);
  if (h == NULL) jc_throw_null();
  return h;
}

int64_t jc_varhandle_op(int64_t o, int64_t a0, int64_t a1, int64_t a2,
                        int64_t a3, int32_t op, const char *desc) {
  jc_varhandle *h = vh_of(o);
  if (desc == NULL) atomic_throw("java/lang/WrongMethodTypeException", "missing descriptor");
  int32_t type = h->type;
  char ptypes[8];
  int32_t np = 0;
  const char *p = strchr(desc, '(');
  if (p == NULL) atomic_throw("java/lang/WrongMethodTypeException", "bad descriptor");
  p++;
  while (*p && *p != ')' && np < 8) {
    ptypes[np++] = vh_next_param(&p);
  }
  char ret = 'V';
  if (*p == ')') p++;
  ret = *p;

  int32_t value_count = 0;
  if (op >= 1 && op <= 4) value_count = 0;
  else if (op >= 5 && op <= 8) value_count = 1;
  else if (op >= 9 && op <= 11) value_count = 1;
  else if (op >= 12 && op <= 19) value_count = 2;
  else if (op >= 20 && op <= 22) value_count = 1;
  else if (op >= 23 && op <= 31) value_count = 1;

  int32_t coord_count = h->kind == VH_KIND_ARRAY ? 2 : (h->kind == VH_KIND_FIELD ? 1 : 0);
  if (np != coord_count + value_count)
    atomic_throw("java/lang/WrongMethodTypeException", "descriptor mismatch");

  int64_t args[4] = {a0, a1, a2, a3};
  int64_t vals[2] = {0, 0};
  for (int32_t i = 0; i < value_count && i < 2; i++) {
    int64_t v = args[coord_count + i];
    if (type != VH_OBJ && ptypes[coord_count + i] == 'L') v = jc_unbox(v);
    vals[i] = v;
  }

  char *ptr = NULL;
  if (h->kind == VH_KIND_FIELD) {
    int64_t obj = args[0];
    if (obj == 0) jc_throw_null();
    if (h->cls != NULL && !jc_instanceof(obj, h->cls)) jc_throw_classcast();
    ptr = (char *)(intptr_t)obj + h->offset;
  } else if (h->kind == VH_KIND_STATIC) {
    if (h->cls != NULL) jc_ensure_class(h->cls);
    ptr = (char *)(intptr_t)h->offset;
  } else {
    int64_t arr = args[0];
    if (arr == 0) jc_throw_null();
    jc_array *a = (jc_array *)(intptr_t)arr;
    int32_t idx = (int32_t)args[1];
    if (idx < 0 || idx >= a->length) jc_throw_index(idx, a->length);
    ptr = a->data + (size_t)idx * (size_t)h->elem_size;
  }

  int64_t res = 0;
  int32_t bitop = 0;
  if (op >= 23 && op <= 25) bitop = 0;
  else if (op >= 26 && op <= 28) bitop = 1;
  else if (op >= 29 && op <= 31) bitop = 2;

  switch (op) {
    case 1: case 2: case 3: case 4: /* get modes */
      res = h->kind == VH_KIND_ARRAY ? vh_array_load(ptr, type) : vh_field_load(ptr, type);
      break;
    case 5: case 6: case 7: case 8: /* set modes */
      if (h->kind == VH_KIND_ARRAY) vh_array_store(ptr, type, vals[0]);
      else vh_field_store(ptr, type, vals[0]);
      break;
    case 9: case 10: case 11: /* getAndSet */
      if (h->kind == VH_KIND_ARRAY) {
        for (;;) {
          int64_t old = vh_array_load(ptr, type);
          if (vh_array_cas(ptr, type, old, vals[0])) { res = old; break; }
        }
      } else {
        int64_t nv = vh_normalize(type, vals[0]);
        int64_t old = __atomic_exchange_n((int64_t *)ptr, nv, __ATOMIC_SEQ_CST);
        res = vh_normalize(type, old);
      }
      break;
    case 12: case 13: case 14: case 15: case 16: /* compareAndSet modes */
      if (h->kind == VH_KIND_ARRAY)
        res = vh_array_cas(ptr, type, vals[0], vals[1]);
      else
        res = vh_field_cas(ptr, type, vals[0], vals[1]);
      break;
    case 17: case 18: case 19: /* compareAndExchange modes */
      if (h->kind == VH_KIND_ARRAY) {
        int64_t old = vh_array_load(ptr, type);
        if (vh_array_cas(ptr, type, old, vals[0] == old ? vals[1] : old)) res = old;
        else {
          /* On failure, re-read the observed value. */
          res = vh_array_load(ptr, type);
        }
      } else {
        int64_t e = vh_normalize(type, vals[0]);
        int64_t u = vh_normalize(type, vals[1]);
        __atomic_compare_exchange_n((int64_t *)ptr, &e, u, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        res = vh_normalize(type, e);
      }
      break;
    case 20: case 21: case 22: /* getAndAdd modes */
      if (type == VH_BOOL || type == VH_OBJ)
        atomic_throw("java/lang/UnsupportedOperationException", "getAndAdd");
      if (h->kind == VH_KIND_ARRAY) {
        for (;;) {
          int64_t old = vh_array_load(ptr, type);
          int64_t next = vh_add_value(type, old, vals[0]);
          if (vh_array_cas(ptr, type, old, next)) { res = old; break; }
        }
      } else {
        for (;;) {
          int64_t old = vh_field_load(ptr, type);
          int64_t next = vh_add_value(type, old, vals[0]);
          if (vh_field_cas(ptr, type, old, next)) { res = old; break; }
        }
      }
      break;
    case 23: case 24: case 25:
    case 26: case 27: case 28:
    case 29: case 30: case 31: /* bitwise modes */
      if (h->kind == VH_KIND_ARRAY) {
        for (;;) {
          int64_t old = vh_array_load(ptr, type);
          int64_t next = vh_bitwise_value(type, old, vals[0], bitop);
          if (vh_array_cas(ptr, type, old, next)) { res = old; break; }
        }
      } else {
        for (;;) {
          int64_t old = vh_field_load(ptr, type);
          int64_t next = vh_bitwise_value(type, old, vals[0], bitop);
          if (vh_field_cas(ptr, type, old, next)) { res = old; break; }
        }
      }
      break;
    default:
      atomic_throw("java/lang/UnsupportedOperationException", "VarHandle access mode");
      break;
  }

  if (ret == 'V') return 0;
  if ((op >= 12 && op <= 16)) return res ? 1 : 0;
  if (ret == 'L' || ret == '[') {
    if (type == VH_OBJ) return res;
    return vh_box_value(type, res);
  }
  return vh_normalize(type, res);
}

void jc_varhandle_fence(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
