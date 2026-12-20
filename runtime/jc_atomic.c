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
  VH_KIND_ARRAY = 2,
  VH_KIND_BYTE_ARRAY = 3,
  VH_KIND_BYTE_BUFFER = 4
};

typedef struct jc_varhandle {
  int32_t kind;
  int32_t type;
  int32_t elem_size;
  int32_t is_final;
  int32_t exact;
  int32_t view_little;
  int32_t adapter_kind;
  int32_t pos;
  int32_t count;
  jc_class *cls;        /* coordinate class for field/static/array */
  jc_class *value_cls;  /* varType */
  char *value_desc;     /* JVM descriptor of field/element type */
  int64_t offset;
  struct jc_varhandle *target;
  int64_t *vals;
  int32_t *idx;
  char **coord_descs;
  jc_class **coord_classes;
  int32_t ncoord;
  int64_t self;
} jc_varhandle;

static char *vh_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  if (out != NULL) memcpy(out, s, n + 1);
  return out;
}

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

static const char *vh_class_desc(jc_class *c, char *buf, size_t n) {
  if (c == NULL || c->name == NULL) return NULL;
  const char *name = c->name;
  if (name[0] == '[') return name;
  if (strcmp(name, "boolean") == 0) return "Z";
  if (strcmp(name, "byte") == 0) return "B";
  if (strcmp(name, "short") == 0) return "S";
  if (strcmp(name, "char") == 0) return "C";
  if (strcmp(name, "int") == 0) return "I";
  if (strcmp(name, "long") == 0) return "J";
  if (strcmp(name, "float") == 0) return "F";
  if (strcmp(name, "double") == 0) return "D";
  if (strcmp(name, "void") == 0) return "V";
  snprintf(buf, n, "L%s;", name);
  return buf;
}

static jc_class *vh_class_of_desc(const char *d) {
  if (d == NULL) return NULL;
  if (d[0] == '[') return jc_class_for_name(d);
  if (d[0] == 'L') {
    char buf[512];
    size_t len = strlen(d);
    if (len < 3) return NULL;
    size_t n = len - 2;
    if (n >= sizeof buf) n = sizeof buf - 1;
    memcpy(buf, d + 1, n);
    buf[n] = '\0';
    return jc_class_for_name(buf);
  }
  switch (d[0]) {
    case 'Z': return jc_class_for_name("boolean");
    case 'B': return jc_class_for_name("byte");
    case 'S': return jc_class_for_name("short");
    case 'C': return jc_class_for_name("char");
    case 'I': return jc_class_for_name("int");
    case 'J': return jc_class_for_name("long");
    case 'F': return jc_class_for_name("float");
    case 'D': return jc_class_for_name("double");
    case 'V': return jc_class_for_name("void");
  }
  return NULL;
}

static int vh_class_assignable(jc_class *from, jc_class *to) {
  if (to == NULL) return 0;
  if (to->name != NULL && strcmp(to->name, "java/lang/Object") == 0) return 1;
  if (from == NULL) return 0;
  for (jc_class *c = from; c != NULL; c = c->super) {
    if (c == to) return 1;
    if (c->name != NULL && to->name != NULL && strcmp(c->name, to->name) == 0)
      return 1;
  }
  if (to->name != NULL && from->interfaces_count > 0) {
    for (int32_t i = 0; i < from->interfaces_count; i++) {
      jc_class *in = (jc_class *)from->interfaces[i];
      if (in != NULL && vh_class_assignable(in, to)) return 1;
    }
  }
  return 0;
}

static int vh_instanceof(int64_t obj, jc_class *want) {
  if (obj == 0 || want == NULL) return 0;
  if (want->kind == JC_KIND_ARRAY) {
    jc_class *ac = jc_class_of(obj);
    if (ac == want) return 1;
    if (ac == NULL || ac->kind != JC_KIND_ARRAY) return 0;
    jc_class *from = ac->component;
    jc_class *to = want->component;
    if (from == NULL || to == NULL) return 0;
    if (from->kind == JC_KIND_PRIMITIVE || to->kind == JC_KIND_PRIMITIVE)
      return from == to || (from->name != NULL && to->name != NULL &&
                            strcmp(from->name, to->name) == 0);
    return vh_class_assignable(from, to);
  }
  return jc_instanceof(obj, want) != 0;
}

static int64_t vh_make(int32_t kind, int32_t type, jc_class *cls,
                       jc_class *value_cls, const char *value_desc,
                       int64_t offset, int32_t is_final, int32_t exact) {
  jc_varhandle *h = (jc_varhandle *)GC_MALLOC(sizeof(jc_varhandle));
  memset(h, 0, sizeof *h);
  h->kind = kind;
  h->type = type;
  h->elem_size = vh_elem_size(type);
  h->is_final = is_final;
  h->exact = exact;
  h->cls = cls;
  h->value_cls = value_cls;
  h->value_desc = vh_strdup(value_desc);
  h->offset = offset;
  jc_class *k = jc_class_for_name("java/lang/invoke/VarHandle");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_varhandle **)((char *)o + 8) = h;
  h->self = (int64_t)(intptr_t)o;
  return (int64_t)(intptr_t)o;
}

int64_t jc_varhandle_new_field(int64_t lookup, int64_t cls, int64_t name,
                               int64_t field_type, int32_t is_static) {
  if (cls == 0 || name == 0 || field_type == 0) jc_throw_null();
  jc_class *target = (jc_class *)(intptr_t)cls;
  char *fname = atomic_to_utf8(name);
  jc_class *decl = NULL;
  int32_t is_static_field = 0, offset = 0, access = 0;
  int64_t addr = 0;
  const char *desc = NULL;
  if (!jc_reflect_field_lookup_decl(target, fname, 1, &decl, &is_static_field,
                                    &offset, &addr, &desc, &access)) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s", fname);
    atomic_throw("java/lang/NoSuchFieldException", msg);
  }
  jc_class *want_class = (jc_class *)(intptr_t)field_type;
  char want_buf[512];
  const char *want_desc = atomic_class_desc(want_class, want_buf, sizeof want_buf);
  if (want_desc == NULL || desc == NULL || strcmp(want_desc, desc) != 0) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s", fname);
    atomic_throw("java/lang/NoSuchFieldException", msg);
  }
  if (!jc_mh_lookup_field_access(lookup, decl, access,
                                 is_static ? NULL : target)) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s", fname);
    atomic_throw("java/lang/IllegalAccessException", msg);
  }
  if ((is_static_field != 0) != (is_static != 0)) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s", fname);
    atomic_throw("java/lang/IllegalAccessException", msg);
  }
  int32_t type = vh_type_of_desc(desc);
  int32_t is_final = (access & 0x0010) != 0;
  if (is_static)
    return vh_make(VH_KIND_STATIC, type, target, want_class, desc, addr,
                   is_final, 0);
  return vh_make(VH_KIND_FIELD, type, target, want_class, desc, offset,
                 is_final, 0);
}

int64_t jc_varhandle_new_array(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)array_cls;
  if (k->kind != JC_KIND_ARRAY)
    atomic_throw("java/lang/IllegalArgumentException", "not an array class");
  jc_class *comp = k->component;
  char desc_buf[512];
  const char *vdesc = NULL;
  if (comp != NULL) {
    vdesc = vh_class_desc(comp, desc_buf, sizeof desc_buf);
  } else if (k->name != NULL && k->name[0] == '[') {
    vdesc = k->name + 1;
  }
  if (vdesc == NULL || vdesc[0] == '\0')
    atomic_throw("java/lang/IllegalArgumentException", "not an array class");
  if (comp == NULL) comp = vh_class_of_desc(vdesc);
  int32_t type = vh_type_of_desc(vdesc);
  return vh_make(VH_KIND_ARRAY, type, k, comp, vdesc, 0, 0, 0);
}


static const char *vh_strdup_c(const char *s) { return vh_strdup(s); }
static char *vh_desc_for_class(jc_class *c) {
  if (c == NULL) return NULL;
  char buf[512];
  const char *d = vh_class_desc(c, buf, sizeof buf);
  return vh_strdup(d != NULL ? d : "");
}

int32_t vh_coord_count(const jc_varhandle *h) {
  if (h->adapter_kind != 0) return h->ncoord;
  switch (h->kind) {
    case VH_KIND_FIELD: return 1;
    case VH_KIND_STATIC: return 0;
    case VH_KIND_ARRAY: case VH_KIND_BYTE_ARRAY: case VH_KIND_BYTE_BUFFER: return 2;
    default: return h->ncoord;
  }
}

const char *vh_coord_desc(const jc_varhandle *h, int i) {
  if (h->adapter_kind != 0) {
    if (i >= 0 && i < h->ncoord) return h->coord_descs[i];
    return "Ljava/lang/Object;";
  }
  if (h->kind == VH_KIND_FIELD) {
    char buf[512];
    const char *d = vh_class_desc(h->cls, buf, sizeof buf);
    if (d == NULL) return "Ljava/lang/Object;";
    return vh_strdup(d);
  }
  if (h->kind == VH_KIND_ARRAY || h->kind == VH_KIND_BYTE_ARRAY ||
      h->kind == VH_KIND_BYTE_BUFFER) {
    if (i == 0) {
      if (h->kind == VH_KIND_BYTE_ARRAY) return "[B";
      if (h->kind == VH_KIND_BYTE_BUFFER) return "Ljava/nio/ByteBuffer;";
      char buf[512];
      const char *d = vh_class_desc(h->cls, buf, sizeof buf);
      return d != NULL ? vh_strdup(d) : "[B";
    }
    return "I";
  }
  return NULL;
}

jc_class *vh_coord_class(const jc_varhandle *h, int i) {
  if (h->adapter_kind != 0) {
    if (i >= 0 && i < h->ncoord) return h->coord_classes[i];
    return jc_class_for_name("java/lang/Object");
  }
  if (h->kind == VH_KIND_FIELD) return h->cls;
  if (i == 0) {
    if (h->kind == VH_KIND_BYTE_ARRAY) return jc_class_for_name("[B");
    if (h->kind == VH_KIND_BYTE_BUFFER) return jc_class_for_name("java/nio/ByteBuffer");
    return h->cls;
  }
  if (i == 1) return jc_class_for_name("int");
  return NULL;
}

static int64_t vh_new_view(int64_t array_cls, int64_t order, int32_t buffer) {
  if (array_cls == 0) jc_throw_null();
  int32_t little = jc_byteorder_le(order);
  jc_class *k = (jc_class *)(intptr_t)array_cls;
  if (k->kind != JC_KIND_ARRAY)
    atomic_throw("java/lang/IllegalArgumentException", "not an array class");
  jc_class *comp = k->component;
  char vbuf[512];
  const char *vdesc = NULL;
  if (comp != NULL && comp->name != NULL) vdesc = vh_class_desc(comp, vbuf, sizeof vbuf);
  if (vdesc == NULL && k->name != NULL && k->name[0] == '[') vdesc = k->name + 1;
  if (vdesc == NULL || vdesc[0] == '\0')
    atomic_throw("java/lang/IllegalArgumentException", "not an array class");
  if (!(vdesc[0] == 'S' || vdesc[0] == 'C' || vdesc[0] == 'I' ||
        vdesc[0] == 'J' || vdesc[0] == 'F' || vdesc[0] == 'D'))
    atomic_throw("java/lang/UnsupportedOperationException", "unsupported view array type");
  if (comp == NULL) comp = vh_class_of_desc(vdesc);
  int32_t type = vh_type_of_desc(vdesc);
  jc_varhandle *h = (jc_varhandle *)GC_MALLOC(sizeof(jc_varhandle));
  memset(h, 0, sizeof *h);
  h->kind = buffer ? VH_KIND_BYTE_BUFFER : VH_KIND_BYTE_ARRAY;
  h->type = type;
  h->elem_size = vh_elem_size(type);
  h->cls = buffer ? jc_class_for_name("java/nio/ByteBuffer") : jc_class_for_name("[B");
  h->value_cls = comp;
  h->value_desc = vh_strdup(vdesc);
  h->view_little = little ? 1 : 0;
  h->adapter_kind = 0;
  jc_class *vhk = jc_class_for_name("java/lang/invoke/VarHandle");
  if (vhk == NULL) vhk = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(vhk);
  *(jc_varhandle **)((char *)o + 8) = h;
  return (int64_t)(intptr_t)o;
}

int64_t jc_varhandle_new_byte_array_view(int64_t array_cls, int64_t order) {
  return vh_new_view(array_cls, order, 0);
}

int64_t jc_varhandle_new_byte_buffer_view(int64_t array_cls, int64_t order) {
  return vh_new_view(array_cls, order, 1);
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
  if (type == VH_BOOL) {
    old = old != 0;
    v = v != 0;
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


/* ------------------------------------------------ VarHandle adapters */

typedef struct {
  char params[16][256];
  int32_t nparams;
  char ret[256];
} VhDescSig;

static int vh_parse_method_desc(const char *desc, VhDescSig *out) {
  if (desc == NULL || desc[0] != '(') return 0;
  const char *p = desc + 1;
  out->nparams = 0;
  while (*p && *p != ')') {
    if (out->nparams >= 16) return 0;
    const char *start = p;
    vh_next_param(&p);
    if (p == start || (size_t)(p - start) >= sizeof(out->params[0])) return 0;
    int len = (int)(p - start);
    memcpy(out->params[out->nparams], start, (size_t)len);
    out->params[out->nparams][len] = '\0';
    out->nparams++;
  }
  if (*p != ')') return 0;
  p++;
  const char *start = p;
  vh_next_param(&p);
  if (p == start || *p != '\0') return 0;
  int len = (int)(p - start);
  if ((size_t)len >= sizeof(out->ret)) return 0;
  memcpy(out->ret, start, (size_t)len);
  out->ret[len] = '\0';
  return 1;
}

static void vh_mh_sig(int64_t mh, VhDescSig *out) {
  if (mh == 0) jc_throw_null();
  char *desc = jc_mh_type_desc_c(mh);
  if (desc == NULL || !vh_parse_method_desc(desc, out))
    atomic_throw("java/lang/IllegalArgumentException", "invalid filter method handle");
}

static int64_t vh_make_adapter_obj(int32_t kind, jc_varhandle *target,
                                   int32_t pos, int32_t count,
                                   jc_varhandle **out) {
  jc_varhandle *a = (jc_varhandle *)GC_MALLOC(sizeof(jc_varhandle));
  memset(a, 0, sizeof *a);
  a->kind = target->kind;
  a->type = target->type;
  a->elem_size = target->elem_size;
  a->is_final = target->is_final;
  a->exact = 0;
  a->view_little = target->view_little;
  a->adapter_kind = kind;
  a->pos = pos;
  a->count = count;
  a->target = target;
  a->cls = target->cls;
  a->value_cls = target->value_cls;
  a->value_desc = vh_strdup(target->value_desc);
  jc_class *k = jc_class_for_name("java/lang/invoke/VarHandle");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_varhandle **)((char *)o + 8) = a;
  a->self = (int64_t)(intptr_t)o;
  if (out != NULL) *out = a;
  return (int64_t)(intptr_t)o;
}

static void vh_copy_coord(jc_varhandle *t, int32_t i, char **desc, jc_class **cls) {
  const char *d = vh_coord_desc(t, i);
  if (d == NULL) d = "Ljava/lang/Object;";
  *desc = vh_strdup(d);
  *cls = vh_coord_class(t, i);
  if (*cls == NULL) *cls = jc_class_for_name("java/lang/Object");
}

static int64_t vh_convert_bound_coord(int64_t obj, const char *desc) {
  if (desc == NULL) return obj;
  if (desc[0] == 'L' || desc[0] == '[') {
    if (obj == 0) return 0;
    jc_class *k = vh_class_of_desc(desc);
    if (k != NULL && !vh_instanceof(obj, k)) jc_throw_classcast();
    return obj;
  }
  if (obj == 0) jc_throw_null();
  jc_class *ok = jc_class_of(obj);
  char *src = vh_desc_for_class(ok);
  return jc_mh_varhandle_convert_value(src, desc, obj);
}

int64_t jc_varhandle_new_filter_value(int64_t target, int64_t to, int64_t from) {
  if (target == 0 || to == 0 || from == 0) jc_throw_null();
  jc_varhandle *t = vh_of(target);
  VhDescSig tsig, fsig;
  vh_mh_sig(to, &tsig);
  vh_mh_sig(from, &fsig);
  if (tsig.nparams != fsig.nparams || tsig.nparams < 1)
    atomic_throw("java/lang/IllegalArgumentException",
                 "filterFromTarget and filterToTarget have different arity");
  if (strcmp(fsig.ret, tsig.params[tsig.nparams - 1]) != 0 ||
      strcmp(fsig.params[fsig.nparams - 1], tsig.ret) != 0)
    atomic_throw("java/lang/IllegalArgumentException",
                 "filterFromTarget and filterToTarget filter types do not match");
  if (t->value_desc == NULL ||
      strcmp(t->value_desc, fsig.params[fsig.nparams - 1]) != 0 ||
      strcmp(t->value_desc, tsig.ret) != 0)
    atomic_throw("java/lang/IllegalArgumentException",
                 "filter type does not match target var handle type");
  int32_t add = tsig.nparams - 1;
  for (int32_t i = 0; i < add; i++) {
    if (strcmp(fsig.params[i], tsig.params[i]) != 0)
      atomic_throw("java/lang/IllegalArgumentException",
                   "filterFromTarget and filterToTarget filter types do not match");
  }
  if (strcmp(fsig.ret, "V") == 0)
    atomic_throw("java/lang/IllegalArgumentException",
                 "filterFromTarget cannot return void");
  int32_t targetN = vh_coord_count(t);
  int32_t newN = targetN + add;
  char **descs = (char **)GC_MALLOC(sizeof(char *) * (size_t)(newN > 0 ? newN : 1));
  jc_class **classes = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(newN > 0 ? newN : 1));
  for (int32_t i = 0; i < targetN; i++)
    vh_copy_coord(t, i, &descs[i], &classes[i]);
  for (int32_t i = 0; i < add; i++) {
    descs[targetN + i] = vh_strdup(fsig.params[i]);
    classes[targetN + i] = vh_class_of_desc(fsig.params[i]);
    if (classes[targetN + i] == NULL)
      classes[targetN + i] = jc_class_for_name("java/lang/Object");
  }
  jc_varhandle *a = NULL;
  int64_t obj = vh_make_adapter_obj(1, t, 0, add, &a);
  a->ncoord = newN;
  a->coord_descs = descs;
  a->coord_classes = classes;
  a->value_desc = vh_strdup(fsig.ret);
  a->value_cls = vh_class_of_desc(fsig.ret);
  a->type = vh_type_of_desc(fsig.ret);
  a->elem_size = vh_elem_size(a->type);
  a->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * 2);
  a->vals[0] = to;
  a->vals[1] = from;
  return obj;
}

int64_t jc_varhandle_new_filter_coordinates(int64_t target, int32_t pos, int64_t filters) {
  if (target == 0 || filters == 0) jc_throw_null();
  jc_varhandle *t = vh_of(target);
  int32_t targetN = vh_coord_count(t);
  if (pos < 0 || pos >= targetN)
    atomic_throw("java/lang/IllegalArgumentException", "Invalid position for coordinate types");
  jc_array *fa = (jc_array *)(intptr_t)filters;
  int32_t n = fa->length;
  if (pos + n > targetN)
    atomic_throw("java/lang/IllegalArgumentException", "Too many filters");
  if (n == 0) return target;
  char **descs = (char **)GC_MALLOC(sizeof(char *) * (size_t)targetN);
  jc_class **classes = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)targetN);
  for (int32_t i = 0; i < targetN; i++)
    vh_copy_coord(t, i, &descs[i], &classes[i]);
  jc_varhandle *a = NULL;
  int64_t obj = vh_make_adapter_obj(2, t, pos, n, &a);
  a->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t i = 0; i < n; i++) {
    int64_t fh = *(int64_t *)(fa->data + (size_t)i * (size_t)fa->elem_size);
    if (fh == 0) jc_throw_null();
    VhDescSig fsig;
    vh_mh_sig(fh, &fsig);
    if (fsig.nparams != 1)
      atomic_throw("java/lang/IllegalArgumentException", "Invalid filter type");
    if (strcmp(fsig.ret, descs[pos + i]) != 0)
      atomic_throw("java/lang/IllegalArgumentException",
                   "Invalid filter type for coordinate type");
    descs[pos + i] = vh_strdup(fsig.params[0]);
    classes[pos + i] = vh_class_of_desc(fsig.params[0]);
    if (classes[pos + i] == NULL)
      classes[pos + i] = jc_class_for_name("java/lang/Object");
    a->vals[i] = fh;
  }
  a->ncoord = targetN;
  a->coord_descs = descs;
  a->coord_classes = classes;
  return obj;
}

int64_t jc_varhandle_new_insert_coordinates(int64_t target, int32_t pos, int64_t values) {
  if (target == 0 || values == 0) jc_throw_null();
  jc_varhandle *t = vh_of(target);
  int32_t targetN = vh_coord_count(t);
  if (pos < 0 || pos >= targetN)
    atomic_throw("java/lang/IllegalArgumentException", "Invalid position for coordinate types");
  jc_array *va = (jc_array *)(intptr_t)values;
  int32_t n = va->length;
  if (pos + n > targetN)
    atomic_throw("java/lang/IllegalArgumentException", "Too many values");
  if (n == 0) return target;
  jc_varhandle *a = NULL;
  int64_t obj = vh_make_adapter_obj(3, t, pos, n, &a);
  a->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t i = 0; i < n; i++) {
    const char *cd = vh_coord_desc(t, pos + i);
    int64_t v = *(int64_t *)(va->data + (size_t)i * (size_t)va->elem_size);
    a->vals[i] = vh_convert_bound_coord(v, cd != NULL ? cd : "Ljava/lang/Object;");
  }
  int32_t newN = targetN - n;
  char **descs = (char **)GC_MALLOC(sizeof(char *) * (size_t)(newN > 0 ? newN : 1));
  jc_class **classes = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(newN > 0 ? newN : 1));
  int32_t j = 0;
  for (int32_t i = 0; i < targetN; i++) {
    if (i >= pos && i < pos + n) continue;
    vh_copy_coord(t, i, &descs[j], &classes[j]);
    j++;
  }
  a->ncoord = newN;
  a->coord_descs = descs;
  a->coord_classes = classes;
  return obj;
}

int64_t jc_varhandle_new_permute_coordinates(int64_t target, int64_t new_types, int64_t reorder) {
  if (target == 0 || new_types == 0 || reorder == 0) jc_throw_null();
  jc_varhandle *t = vh_of(target);
  int32_t targetN = vh_coord_count(t);
  int32_t newN = jc_list_size(new_types);
  char **descs = (char **)GC_MALLOC(sizeof(char *) * (size_t)(newN > 0 ? newN : 1));
  jc_class **classes = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(newN > 0 ? newN : 1));
  for (int32_t i = 0; i < newN; i++) {
    int64_t c = jc_list_get(new_types, i);
    if (c == 0) jc_throw_null();
    jc_class *ck = (jc_class *)(intptr_t)c;
    char buf[512];
    const char *cd = vh_class_desc(ck, buf, sizeof buf);
    if (cd == NULL) cd = "Ljava/lang/Object;";
    if (strcmp(cd, "V") == 0)
      atomic_throw("java/lang/IllegalArgumentException", "void coordinate type");
    descs[i] = vh_strdup(cd);
    classes[i] = ck;
  }
  jc_array *ra = (jc_array *)(intptr_t)reorder;
  int32_t rn = ra->length;
  if (rn != targetN)
    atomic_throw("java/lang/IllegalArgumentException", "reorder length mismatch");
  int32_t *idx = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(rn > 0 ? rn : 1));
  for (int32_t i = 0; i < rn; i++) {
    int32_t z = *(int32_t *)(ra->data + (size_t)i * (size_t)ra->elem_size);
    if (z < 0 || z >= newN)
      atomic_throw("java/lang/IllegalArgumentException", "reorder index out of range");
    const char *td = vh_coord_desc(t, i);
    if (td == NULL || strcmp(td, descs[z]) != 0)
      atomic_throw("java/lang/IllegalArgumentException", "coordinate type mismatch");
    idx[i] = z;
  }
  jc_varhandle *a = NULL;
  int64_t obj = vh_make_adapter_obj(4, t, 0, targetN, &a);
  a->idx = idx;
  a->ncoord = newN;
  a->coord_descs = descs;
  a->coord_classes = classes;
  return obj;
}

int64_t jc_varhandle_new_collect_coordinates(int64_t target, int32_t pos, int64_t filter) {
  if (target == 0 || filter == 0) jc_throw_null();
  jc_varhandle *t = vh_of(target);
  int32_t targetN = vh_coord_count(t);
  if (pos < 0 || pos >= targetN)
    atomic_throw("java/lang/IllegalArgumentException", "Invalid position for coordinate types");
  VhDescSig fsig;
  vh_mh_sig(filter, &fsig);
  if (strcmp(fsig.ret, "V") == 0)
    atomic_throw("java/lang/IllegalArgumentException", "filter cannot be void");
  const char *td = vh_coord_desc(t, pos);
  if (td == NULL || strcmp(fsig.ret, td) != 0)
    atomic_throw("java/lang/IllegalArgumentException", "Invalid filter type for coordinate type");
  int32_t k = fsig.nparams;
  int32_t newN = targetN - 1 + k;
  char **descs = (char **)GC_MALLOC(sizeof(char *) * (size_t)(newN > 0 ? newN : 1));
  jc_class **classes = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(newN > 0 ? newN : 1));
  int32_t j = 0;
  for (int32_t i = 0; i < pos; i++) {
    vh_copy_coord(t, i, &descs[j], &classes[j]);
    j++;
  }
  for (int32_t i = 0; i < k; i++) {
    descs[j] = vh_strdup(fsig.params[i]);
    classes[j] = vh_class_of_desc(fsig.params[i]);
    if (classes[j] == NULL) classes[j] = jc_class_for_name("java/lang/Object");
    j++;
  }
  for (int32_t i = pos + 1; i < targetN; i++) {
    vh_copy_coord(t, i, &descs[j], &classes[j]);
    j++;
  }
  jc_varhandle *a = NULL;
  int64_t obj = vh_make_adapter_obj(5, t, pos, k, &a);
  a->vals = (int64_t *)GC_MALLOC(sizeof(int64_t));
  a->vals[0] = filter;
  a->ncoord = newN;
  a->coord_descs = descs;
  a->coord_classes = classes;
  return obj;
}

int64_t jc_varhandle_new_drop_coordinates(int64_t target, int32_t pos, int64_t types) {
  if (target == 0 || types == 0) jc_throw_null();
  jc_varhandle *t = vh_of(target);
  int32_t targetN = vh_coord_count(t);
  if (pos < 0 || pos > targetN)
    atomic_throw("java/lang/IllegalArgumentException", "Invalid position for coordinate types");
  jc_array *ca = (jc_array *)(intptr_t)types;
  int32_t n = ca->length;
  if (n == 0) return target;
  int32_t newN = targetN + n;
  char **descs = (char **)GC_MALLOC(sizeof(char *) * (size_t)newN);
  jc_class **classes = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)newN);
  int32_t j = 0;
  for (int32_t i = 0; i < pos; i++) {
    vh_copy_coord(t, i, &descs[j], &classes[j]);
    j++;
  }
  for (int32_t i = 0; i < n; i++) {
    int64_t c = *(int64_t *)(ca->data + (size_t)i * (size_t)ca->elem_size);
    if (c == 0) jc_throw_null();
    jc_class *ck = (jc_class *)(intptr_t)c;
    char buf[512];
    const char *cd = vh_class_desc(ck, buf, sizeof buf);
    if (cd == NULL) cd = "Ljava/lang/Object;";
    if (strcmp(cd, "V") == 0)
      atomic_throw("java/lang/IllegalArgumentException", "void coordinate type");
    descs[j] = vh_strdup(cd);
    classes[j] = ck;
    j++;
  }
  for (int32_t i = pos; i < targetN; i++) {
    vh_copy_coord(t, i, &descs[j], &classes[j]);
    j++;
  }
  jc_varhandle *a = NULL;
  int64_t obj = vh_make_adapter_obj(6, t, pos, n, &a);
  a->ncoord = newN;
  a->coord_descs = descs;
  a->coord_classes = classes;
  return obj;
}

/* AccessMode ordinals (Java 21) mapped to internal operation codes. */
static const char *vh_access_mode_names[31] = {
  "GET", "SET", "GET_VOLATILE", "SET_VOLATILE",
  "GET_ACQUIRE", "SET_RELEASE", "GET_OPAQUE", "SET_OPAQUE",
  "COMPARE_AND_SET", "COMPARE_AND_EXCHANGE",
  "COMPARE_AND_EXCHANGE_ACQUIRE", "COMPARE_AND_EXCHANGE_RELEASE",
  "WEAK_COMPARE_AND_SET_PLAIN", "WEAK_COMPARE_AND_SET",
  "WEAK_COMPARE_AND_SET_ACQUIRE", "WEAK_COMPARE_AND_SET_RELEASE",
  "GET_AND_SET", "GET_AND_SET_ACQUIRE", "GET_AND_SET_RELEASE",
  "GET_AND_ADD", "GET_AND_ADD_ACQUIRE", "GET_AND_ADD_RELEASE",
  "GET_AND_BITWISE_OR", "GET_AND_BITWISE_OR_RELEASE", "GET_AND_BITWISE_OR_ACQUIRE",
  "GET_AND_BITWISE_AND", "GET_AND_BITWISE_AND_RELEASE", "GET_AND_BITWISE_AND_ACQUIRE",
  "GET_AND_BITWISE_XOR", "GET_AND_BITWISE_XOR_RELEASE", "GET_AND_BITWISE_XOR_ACQUIRE"
};

int32_t jc_varhandle_access_mode_op(int32_t ordinal) {
  switch (ordinal) {
    case 0: return 1;   /* GET */
    case 1: return 5;   /* SET */
    case 2: return 2;   /* GET_VOLATILE */
    case 3: return 6;   /* SET_VOLATILE */
    case 4: return 4;   /* GET_ACQUIRE */
    case 5: return 8;   /* SET_RELEASE */
    case 6: return 3;   /* GET_OPAQUE */
    case 7: return 7;   /* SET_OPAQUE */
    case 8: return 12;  /* COMPARE_AND_SET */
    case 9: return 17;  /* COMPARE_AND_EXCHANGE */
    case 10: return 18; /* COMPARE_AND_EXCHANGE_ACQUIRE */
    case 11: return 19; /* COMPARE_AND_EXCHANGE_RELEASE */
    case 12: return 13; /* WEAK_COMPARE_AND_SET_PLAIN */
    case 13: return 14; /* WEAK_COMPARE_AND_SET */
    case 14: return 15; /* WEAK_COMPARE_AND_SET_ACQUIRE */
    case 15: return 16; /* WEAK_COMPARE_AND_SET_RELEASE */
    case 16: return 9;  /* GET_AND_SET */
    case 17: return 10; /* GET_AND_SET_ACQUIRE */
    case 18: return 11; /* GET_AND_SET_RELEASE */
    case 19: return 20; /* GET_AND_ADD */
    case 20: return 21; /* GET_AND_ADD_ACQUIRE */
    case 21: return 22; /* GET_AND_ADD_RELEASE */
    case 22: return 23; /* GET_AND_BITWISE_OR */
    case 23: return 25; /* GET_AND_BITWISE_OR_RELEASE */
    case 24: return 24; /* GET_AND_BITWISE_OR_ACQUIRE */
    case 25: return 26; /* GET_AND_BITWISE_AND */
    case 26: return 28; /* GET_AND_BITWISE_AND_RELEASE */
    case 27: return 27; /* GET_AND_BITWISE_AND_ACQUIRE */
    case 28: return 29; /* GET_AND_BITWISE_XOR */
    case 29: return 31; /* GET_AND_BITWISE_XOR_RELEASE */
    case 30: return 30; /* GET_AND_BITWISE_XOR_ACQUIRE */
  }
  return 0;
}

const char *jc_varhandle_access_mode_name(int32_t ordinal) {
  if (ordinal < 0 || ordinal >= 31) return NULL;
  return vh_access_mode_names[ordinal];
}

static int64_t vh_am_cache[31];

int64_t jc_varhandle_access_mode(int32_t ordinal) {
  if (ordinal < 0 || ordinal >= 31)
    atomic_throw("java/lang/IllegalArgumentException", "bad AccessMode ordinal");
  if (vh_am_cache[ordinal] != 0) return vh_am_cache[ordinal];
  jc_class *k = jc_class_for_name("java/lang/invoke/VarHandle$AccessMode");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  const char *name = vh_access_mode_names[ordinal];
  int64_t n = jc_string_from_utf8(name, (int32_t)strlen(name));
  jc_enum_init((int64_t)(intptr_t)o, n, ordinal);
  vh_am_cache[ordinal] = (int64_t)(intptr_t)o;
  return vh_am_cache[ordinal];
}

int64_t jc_varhandle_access_mode_values(void) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/invoke/VarHandle$AccessMode;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, 31, 8);
  for (int32_t i = 0; i < 31; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = jc_varhandle_access_mode(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_varhandle_access_mode_valueOf(int64_t name) {
  if (name == 0) jc_throw_null();
  char *want = atomic_to_utf8(name);
  for (int32_t i = 0; i < 31; i++) {
    if (strcmp(want, vh_access_mode_names[i]) == 0)
      return jc_varhandle_access_mode(i);
  }
  char msg[128];
  snprintf(msg, sizeof msg, "No enum constant %s", want);
  atomic_throw("java/lang/IllegalArgumentException", msg);
  return 0;
}

static int32_t vh_mode_supported(const jc_varhandle *h, int32_t op) {
  if (h->adapter_kind != 0 && h->target != NULL)
    return vh_mode_supported(h->target, op);
  if (op >= 5 && h->is_final) return 0;
  if (op >= 20 && op <= 22)
    return h->type != VH_BOOL && h->type != VH_OBJ;
  if (op >= 23 && op <= 31)
    return h->type != VH_FLOAT && h->type != VH_DOUBLE && h->type != VH_OBJ;
  return 1;
}

static int32_t vh_mode_ordinal(int64_t mode_obj) {
  if (mode_obj == 0) jc_throw_null();
  return jc_enum_ordinal(mode_obj);
}

int32_t jc_varhandle_is_supported(int64_t o, int64_t mode_obj) {
  jc_varhandle *h = vh_of(o);
  int32_t op = jc_varhandle_access_mode_op(vh_mode_ordinal(mode_obj));
  if (op == 0) return 0;
  return vh_mode_supported(h, op);
}

static void vh_append_desc(char *buf, size_t cap, size_t *n, const char *s) {
  if (s == NULL) return;
  while (*s && *n + 1 < cap) buf[(*n)++] = *s++;
  buf[*n] = '\0';
}

static char *vh_access_mode_desc(const jc_varhandle *h, int32_t op) {
  char buf[2048];
  size_t n = 0;
  buf[0] = '\0';
  vh_append_desc(buf, sizeof buf, &n, "(");
  int32_t coord_count = vh_coord_count(h);
  for (int32_t ci = 0; ci < coord_count; ci++) {
    const char *cd = vh_coord_desc(h, ci);
    vh_append_desc(buf, sizeof buf, &n, cd ? cd : "Ljava/lang/Object;");
  }
  int32_t value_count = 0;
  if (op >= 5 && op <= 8) value_count = 1;
  else if (op >= 9 && op <= 11) value_count = 1;
  else if (op >= 12 && op <= 19) value_count = 2;
  else if (op >= 20 && op <= 22) value_count = 1;
  else if (op >= 23 && op <= 31) value_count = 1;
  for (int32_t i = 0; i < value_count; i++)
    vh_append_desc(buf, sizeof buf, &n, h->value_desc ? h->value_desc : "Ljava/lang/Object;");
  vh_append_desc(buf, sizeof buf, &n, ")");
  if (op >= 5 && op <= 8)
    vh_append_desc(buf, sizeof buf, &n, "V");
  else if (op >= 12 && op <= 16)
    vh_append_desc(buf, sizeof buf, &n, "Z");
  else
    vh_append_desc(buf, sizeof buf, &n, h->value_desc ? h->value_desc : "Ljava/lang/Object;");
  return vh_strdup(buf);
}

int64_t jc_varhandle_access_mode_type(int64_t o, int64_t mode_obj) {
  jc_varhandle *h = vh_of(o);
  int32_t op = jc_varhandle_access_mode_op(vh_mode_ordinal(mode_obj));
  if (op == 0) atomic_throw("java/lang/IllegalArgumentException", "bad AccessMode");
  char *desc = vh_access_mode_desc(h, op);
  return jc_mh_method_type_from_desc(desc);
}

int64_t jc_varhandle_to_method_handle(int64_t o, int64_t mode_obj) {
  jc_varhandle *h = vh_of(o);
  int32_t op = jc_varhandle_access_mode_op(vh_mode_ordinal(mode_obj));
  if (op == 0) atomic_throw("java/lang/IllegalArgumentException", "bad AccessMode");
  char *desc = vh_access_mode_desc(h, op);
  return jc_mh_make_varhandle(o, op, desc);
}

int32_t jc_varhandle_has_exact(int64_t o) {
  jc_varhandle *h = vh_of(o);
  return h->exact ? 1 : 0;
}

int64_t jc_varhandle_with_exact(int64_t o, int32_t exact) {
  jc_varhandle *h = vh_of(o);
  jc_varhandle *n = (jc_varhandle *)GC_MALLOC(sizeof(jc_varhandle));
  *n = *h;
  n->exact = exact ? 1 : 0;
  jc_class *k = jc_class_for_name("java/lang/invoke/VarHandle");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *obj = (jc_object *)jc_alloc(k);
  *(jc_varhandle **)((char *)obj + 8) = n;
  n->self = (int64_t)(intptr_t)obj;
  return (int64_t)(intptr_t)obj;
}

int64_t jc_varhandle_var_type(int64_t o) {
  jc_varhandle *h = vh_of(o);
  jc_class *k = h->value_cls;
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)k;
}

int64_t jc_varhandle_coordinate_types(int64_t o) {
  jc_varhandle *h = vh_of(o);
  jc_class *listk = jc_class_for_name("java/util/ArrayList");
  if (listk == NULL) listk = jc_class_for_name("java/lang/Object");
  jc_object *list = (jc_object *)jc_alloc(listk);
  jc_list_init((int64_t)(intptr_t)list);
  int32_t cc = vh_coord_count(h);
  for (int32_t i = 0; i < cc; i++) {
    jc_class *ck = vh_coord_class(h, i);
    if (ck == NULL) ck = jc_class_for_name("java/lang/Object");
    jc_list_add((int64_t)(intptr_t)list, (int64_t)(intptr_t)ck);
  }
  return (int64_t)(intptr_t)list;
}

static void vh_class_string(jc_class *c, char *out, size_t cap) {
  if (c == NULL) {
    snprintf(out, cap, "null");
    return;
  }
  int64_t s = jc_obj_toString((int64_t)(intptr_t)c);
  char *u = s != 0 ? atomic_to_utf8(s) : NULL;
  snprintf(out, cap, "%s", u != NULL ? u : "?");
}

int64_t jc_varhandle_to_string(int64_t o) {
  jc_varhandle *h = vh_of(o);
  char vt[512], cc0[512], cc1[512], buf[2048];
  vh_class_string(h->value_cls, vt, sizeof vt);
  int32_t cc = vh_coord_count(h);
  if (cc == 1) {
    vh_class_string(vh_coord_class(h, 0), cc0, sizeof cc0);
    snprintf(buf, sizeof buf, "VarHandle[varType=%s, coord=[%s]]", vt, cc0);
  } else if (cc >= 2) {
    vh_class_string(vh_coord_class(h, 0), cc0, sizeof cc0);
    vh_class_string(vh_coord_class(h, 1), cc1, sizeof cc1);
    snprintf(buf, sizeof buf, "VarHandle[varType=%s, coord=[%s, %s]]", vt, cc0, cc1);
  } else {
    snprintf(buf, sizeof buf, "VarHandle[varType=%s, coord=[]]", vt);
  }
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

static void vh_copy_type(char *dst, size_t cap, const char *src, int len) {
  if (len < 0 || (size_t)len >= cap)
    atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad descriptor");
  memcpy(dst, src, (size_t)len);
  dst[len] = '\0';
}


static int32_t vh_view_size(int32_t type) {
  switch (type) {
    case VH_SHORT: case VH_CHAR: return 2;
    case VH_INT: case VH_FLOAT: return 4;
    default: return 8;
  }
}

static int64_t vh_view_load(const uint8_t *p, int32_t type, int32_t little) {
  int32_t size = vh_view_size(type);
  uint64_t raw = 0;
  if (little) {
    for (int32_t i = size - 1; i >= 0; i--) raw = (raw << 8) | p[i];
  } else {
    for (int32_t i = 0; i < size; i++) raw = (raw << 8) | p[i];
  }
  switch (type) {
    case VH_SHORT: return (int64_t)(int16_t)(uint16_t)raw;
    case VH_CHAR: return (int64_t)(uint16_t)raw;
    case VH_INT: return (int64_t)(int32_t)(uint32_t)raw;
    case VH_FLOAT: return (int64_t)(uint32_t)raw;
    case VH_LONG: return (int64_t)raw;
    case VH_DOUBLE: return (int64_t)raw;
    default: return (int64_t)raw;
  }
}

static void vh_view_store(uint8_t *p, int32_t type, int64_t v, int32_t little) {
  int32_t size = vh_view_size(type);
  uint64_t raw = (uint64_t)v;
  if (little) {
    for (int32_t i = 0; i < size; i++) { p[i] = (uint8_t)(raw & 0xFF); raw >>= 8; }
  } else {
    for (int32_t i = size - 1; i >= 0; i--) { p[i] = (uint8_t)(raw & 0xFF); raw >>= 8; }
  }
}

typedef struct {
  int64_t mh;
  const char *desc;
  int64_t *args;
  int32_t nargs;
} VhFilterCall;

static int64_t vh_filter_call_ctx(void *p) {
  VhFilterCall *c = (VhFilterCall *)p;
  return jc_mh_invoke_raw_desc(c->mh, c->desc, c->args, c->nargs);
}

static int64_t vh_call_filter(int64_t mh, int64_t *args, int32_t nargs) {
  if (mh == 0) jc_throw_null();
  char *desc = jc_mh_type_desc_c(mh);
  if (desc == NULL)
    atomic_throw("java/lang/IllegalArgumentException", "invalid filter method handle");
  VhFilterCall c;
  c.mh = mh;
  c.desc = desc;
  c.args = args;
  c.nargs = nargs;
  int64_t res = 0, exc = 0;
  if (!jc_catch_java_call(vh_filter_call_ctx, &c, &res, &exc))
    return res;
  jc_class *rk = jc_class_for_name("java/lang/RuntimeException");
  jc_class *ek = jc_class_for_name("java/lang/Error");
  if ((rk != NULL && jc_instanceof(exc, rk)) ||
      (ek != NULL && jc_instanceof(exc, ek)))
    jc_throw(exc);
  jc_class *isk = jc_class_for_name("java/lang/IllegalStateException");
  if (isk == NULL) isk = jc_class_for_name("java/lang/RuntimeException");
  jc_throwable *t = (jc_throwable *)jc_alloc(isk);
  const char *msg = "Adapter handle threw checked exception";
  jc_throwable_init_cause((int64_t)(intptr_t)t,
                          jc_string_from_utf8(msg, (int32_t)strlen(msg)), exc);
  jc_throw((int64_t)(intptr_t)t);
  return 0;
}

static int64_t vh_invoke_target_raw(jc_varhandle *t, int32_t op, int64_t *targs) {
  char *tdesc = vh_access_mode_desc(t, op);
  return jc_varhandle_op(t->self, targs[0], targs[1], targs[2], targs[3],
                         targs[4], targs[5], targs[6], targs[7], op, tdesc);
}

static int64_t vh_adapter_target_result(jc_varhandle *a, int32_t op,
                                        int64_t *targs, const char *rbuf) {
  jc_varhandle *t = a->target;
  int64_t res = vh_invoke_target_raw(t, op, targs);
  if (op >= 5 && op <= 8) return 0;
  if (op >= 12 && op <= 16)
    return jc_mh_varhandle_convert_return("Z", rbuf, res);
  return jc_mh_varhandle_convert_return(t->value_desc, rbuf, res);
}

static int64_t vh_adapter_op(jc_varhandle *a, int32_t op, int32_t coord_count,
                             int32_t value_count, int64_t *cargs,
                             int64_t *vals, const char *rbuf) {
  jc_varhandle *t = a->target;
  if (t == NULL)
    atomic_throw("java/lang/IllegalStateException", "uninitialized VarHandle adapter");
  int32_t targetN = vh_coord_count(t);
  int64_t targs[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  switch (a->adapter_kind) {
    case 1: {
      int32_t addN = a->count;
      int32_t newN = targetN + addN;
      if (coord_count != newN)
        atomic_throw("java/lang/invoke/WrongMethodTypeException", "coord count mismatch");
      int64_t fargs[8];
      for (int32_t i = 0; i < targetN; i++) targs[i] = cargs[i];
      for (int32_t i = 0; i < addN; i++) fargs[i] = cargs[targetN + i];
      int64_t to = a->vals[0];
      int64_t from = a->vals[1];
      if (op >= 1 && op <= 4) {
        int64_t rt = vh_invoke_target_raw(t, op, targs);
        fargs[addN] = rt;
        int64_t rs = vh_call_filter(from, fargs, addN + 1);
        return jc_mh_varhandle_convert_return(a->value_desc, rbuf, rs);
      }
      if (op >= 5 && op <= 8) {
        fargs[addN] = vals[0];
        int64_t tv = vh_call_filter(to, fargs, addN + 1);
        targs[targetN] = tv;
        vh_invoke_target_raw(t, op, targs);
        return 0;
      }
      if (op >= 12 && op <= 16) {
        fargs[addN] = vals[0];
        int64_t te = vh_call_filter(to, fargs, addN + 1);
        fargs[addN] = vals[1];
        int64_t tu = vh_call_filter(to, fargs, addN + 1);
        targs[targetN] = te;
        targs[targetN + 1] = tu;
        int64_t rb = vh_invoke_target_raw(t, op, targs);
        return jc_mh_varhandle_convert_return("Z", rbuf, rb);
      }
      if (op >= 17 && op <= 19) {
        fargs[addN] = vals[0];
        int64_t te = vh_call_filter(to, fargs, addN + 1);
        fargs[addN] = vals[1];
        int64_t tu = vh_call_filter(to, fargs, addN + 1);
        targs[targetN] = te;
        targs[targetN + 1] = tu;
        int64_t rt = vh_invoke_target_raw(t, op, targs);
        fargs[addN] = rt;
        int64_t rs = vh_call_filter(from, fargs, addN + 1);
        return jc_mh_varhandle_convert_return(a->value_desc, rbuf, rs);
      }
      fargs[addN] = vals[0];
      int64_t tv = vh_call_filter(to, fargs, addN + 1);
      targs[targetN] = tv;
      int64_t rt = vh_invoke_target_raw(t, op, targs);
      fargs[addN] = rt;
      int64_t rs = vh_call_filter(from, fargs, addN + 1);
      return jc_mh_varhandle_convert_return(a->value_desc, rbuf, rs);
    }
    case 2: {
      int32_t nf = a->count;
      for (int32_t i = 0; i < targetN; i++) targs[i] = cargs[i];
      for (int32_t i = 0; i < nf; i++) {
        int32_t ci = a->pos + i;
        int64_t fargs[1] = { cargs[ci] };
        targs[ci] = vh_call_filter(a->vals[i], fargs, 1);
      }
      for (int32_t i = 0; i < value_count; i++) targs[targetN + i] = vals[i];
      return vh_adapter_target_result(a, op, targs, rbuf);
    }
    case 3: {
      int32_t n = a->count;
      for (int32_t i = 0; i < targetN; i++) {
        if (i < a->pos) targs[i] = cargs[i];
        else if (i < a->pos + n) targs[i] = a->vals[i - a->pos];
        else targs[i] = cargs[i - n];
      }
      for (int32_t i = 0; i < value_count; i++) targs[targetN + i] = vals[i];
      return vh_adapter_target_result(a, op, targs, rbuf);
    }
    case 4: {
      for (int32_t i = 0; i < targetN; i++) targs[i] = cargs[a->idx[i]];
      for (int32_t i = 0; i < value_count; i++) targs[targetN + i] = vals[i];
      return vh_adapter_target_result(a, op, targs, rbuf);
    }
    case 5: {
      int32_t k = a->count;
      for (int32_t i = 0; i < a->pos; i++) targs[i] = cargs[i];
      int64_t fargs[8];
      for (int32_t i = 0; i < k; i++) fargs[i] = cargs[a->pos + i];
      targs[a->pos] = vh_call_filter(a->vals[0], fargs, k);
      for (int32_t i = a->pos + 1; i < targetN; i++)
        targs[i] = cargs[i + k - 1];
      for (int32_t i = 0; i < value_count; i++) targs[targetN + i] = vals[i];
      return vh_adapter_target_result(a, op, targs, rbuf);
    }
    case 6: {
      int32_t n = a->count;
      for (int32_t i = 0; i < targetN; i++) {
        if (i < a->pos) targs[i] = cargs[i];
        else targs[i] = cargs[i + n];
      }
      for (int32_t i = 0; i < value_count; i++) targs[targetN + i] = vals[i];
      return vh_adapter_target_result(a, op, targs, rbuf);
    }
  }
  atomic_throw("java/lang/IllegalStateException", "bad VarHandle adapter");
  return 0;
}

int64_t jc_varhandle_op(int64_t o, int64_t a0, int64_t a1, int64_t a2,
                        int64_t a3, int64_t a4, int64_t a5, int64_t a6,
                        int64_t a7, int32_t op, const char *desc) {
  jc_varhandle *h = vh_of(o);
  if (desc == NULL) atomic_throw("java/lang/invoke/WrongMethodTypeException", "missing descriptor");
  int32_t type = h->type;
  const char *p = strchr(desc, '(');
  if (p == NULL) atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad descriptor");
  p++;
  const char *tstart[8];
  int tlen[8];
  char ptypes[8];
  int32_t np = 0;
  while (*p && *p != ')' && np < 8) {
    tstart[np] = p;
    ptypes[np] = vh_next_param(&p);
    tlen[np] = (int)(p - tstart[np]);
    if (tlen[np] <= 0)
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad descriptor");
    np++;
  }
  if (*p != ')')
    atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad descriptor");
  p++;
  if (*p == '\0')
    atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad descriptor");
  const char *ret_start = p;
  int ret_len = (int)strlen(p);
  char ret = *p;

  int32_t value_count = 0;
  if (op >= 1 && op <= 4) value_count = 0;
  else if (op >= 5 && op <= 8) value_count = 1;
  else if (op >= 9 && op <= 11) value_count = 1;
  else if (op >= 12 && op <= 19) value_count = 2;
  else if (op >= 20 && op <= 22) value_count = 1;
  else if (op >= 23 && op <= 31) value_count = 1;

  int32_t coord_count = vh_coord_count(h);
  if (np != coord_count + value_count)
    atomic_throw("java/lang/invoke/WrongMethodTypeException", "descriptor mismatch");

  char pbuf[8][512];
  for (int32_t i = 0; i < np; i++)
    vh_copy_type(pbuf[i], sizeof pbuf[i], tstart[i], tlen[i]);
  char rbuf[512];
  vh_copy_type(rbuf, sizeof rbuf, ret_start, ret_len);

  if (h->exact) {
    for (int32_t i = 0; i < coord_count; i++) {
      const char *cd = vh_coord_desc(h, i);
      if (cd == NULL || strcmp(pbuf[i], cd) != 0)
        atomic_throw("java/lang/invoke/WrongMethodTypeException", "exact coordinate mismatch");
    }
    for (int32_t i = 0; i < value_count; i++) {
      if (strcmp(pbuf[coord_count + i], h->value_desc) != 0)
        atomic_throw("java/lang/invoke/WrongMethodTypeException", "exact value mismatch");
    }
    const char *expected_ret = (op >= 5 && op <= 8) ? "V"
                             : ((op >= 12 && op <= 16) ? "Z" : h->value_desc);
    if (strcmp(rbuf, expected_ret) != 0)
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "exact return mismatch");
  }

  int64_t args[8] = {a0, a1, a2, a3, a4, a5, a6, a7};
  if (h->adapter_kind != 0) {
    int64_t cargs[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (int32_t i = 0; i < coord_count; i++) {
      const char *cd = vh_coord_desc(h, i);
      cargs[i] = jc_mh_varhandle_convert_value(pbuf[i], cd != NULL ? cd : "Ljava/lang/Object;", args[i]);
    }
    int64_t avals[2] = {0, 0};
    for (int32_t i = 0; i < value_count && i < 2; i++)
      avals[i] = jc_mh_varhandle_convert_value(pbuf[coord_count + i], h->value_desc,
                                               args[coord_count + i]);
    return vh_adapter_op(h, op, coord_count, value_count, cargs, avals, rbuf);
  }
  int64_t vals[2] = {0, 0};
  char *ptr = NULL;
  int32_t view_idx = 0;
  int32_t static_ref = h->kind == VH_KIND_STATIC && h->type == VH_OBJ;

  if (h->kind == VH_KIND_FIELD) {
    if (!(ptypes[0] == 'L' || ptypes[0] == '['))
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad receiver type");
    int64_t obj = args[0];
    if (obj == 0) jc_throw_null();
    if (!vh_instanceof(obj, h->cls)) jc_throw_classcast();
    ptr = (char *)(intptr_t)obj + h->offset;
  } else if (h->kind == VH_KIND_STATIC) {
    if (h->cls != NULL) jc_ensure_class(h->cls);
    int64_t *sp = static_ref
        ? jc_static_ref_slot_ptr(h->cls, (void *)(intptr_t)h->offset)
        : jc_static_slot_ptr(h->cls, (void *)(intptr_t)h->offset);
    ptr = (char *)(sp != NULL ? sp : (int64_t *)(intptr_t)h->offset);
  } else if (h->kind == VH_KIND_BYTE_ARRAY || h->kind == VH_KIND_BYTE_BUFFER) {
    if (!(ptypes[0] == 'L' || ptypes[0] == '['))
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad view coordinate type");
    int64_t obj = args[0];
    if (obj == 0) jc_throw_null();
    if (!vh_instanceof(obj, h->cls)) jc_throw_classcast();
    int64_t idx_val = 0;
    if (ptypes[1] == 'B' || ptypes[1] == 'S' || ptypes[1] == 'C' || ptypes[1] == 'I') {
      idx_val = args[1];
    } else if (ptypes[1] == 'L' || ptypes[1] == '[') {
      idx_val = jc_mh_varhandle_convert_value(pbuf[1], "I", args[1]);
    } else {
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad view index type");
    }
    int32_t idx = (int32_t)idx_val;
    int32_t size = h->elem_size;
    view_idx = idx;
    if (h->kind == VH_KIND_BYTE_ARRAY) {
      jc_array *a = (jc_array *)(intptr_t)obj;
      if (idx < 0 || idx + size > a->length) jc_throw_index(idx, a->length);
      ptr = a->data + (size_t)idx;
    } else {
      int32_t lim = jc_bb_limit(obj);
      if (idx < 0 || idx + size > lim) {
        char msg[128];
        snprintf(msg, sizeof msg, "index %d out of bounds for length %d", idx, lim);
        jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), msg);
      }
      ptr = (char *)jc_bb_data(obj) + idx;
    }
  } else {
    if (!(ptypes[0] == 'L' || ptypes[0] == '['))
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad array type");
    int64_t arr = args[0];
    if (arr == 0) jc_throw_null();
    if (!vh_instanceof(arr, h->cls)) jc_throw_classcast();
    int64_t idx_val = 0;
    if (ptypes[1] == 'B' || ptypes[1] == 'S' || ptypes[1] == 'C' || ptypes[1] == 'I') {
      idx_val = args[1];
    } else if (ptypes[1] == 'L' || ptypes[1] == '[') {
      idx_val = jc_mh_varhandle_convert_value(pbuf[1], "I", args[1]);
    } else {
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "bad array index type");
    }
    jc_array *a = (jc_array *)(intptr_t)arr;
    int32_t idx = (int32_t)idx_val;
    if (idx < 0 || idx >= a->length) jc_throw_index(idx, a->length);
    ptr = a->data + (size_t)idx * (size_t)h->elem_size;
  }

  for (int32_t i = 0; i < value_count && i < 2; i++) {
    vals[i] = jc_mh_varhandle_convert_value(pbuf[coord_count + i],
                                            h->value_desc,
                                            args[coord_count + i]);
  }

  if (!vh_mode_supported(h, op))
    atomic_throw("java/lang/UnsupportedOperationException", "unsupported VarHandle access mode");

  int64_t res = 0;
  int32_t bitop = 0;
  if (op >= 23 && op <= 25) bitop = 0;
  else if (op >= 26 && op <= 28) bitop = 1;
  else if (op >= 29 && op <= 31) bitop = 2;

  if (h->kind == VH_KIND_BYTE_ARRAY || h->kind == VH_KIND_BYTE_BUFFER) {
    uint8_t *bp = (uint8_t *)ptr;
    int32_t little = h->view_little;
    if (op != 1 && op != 5 && h->elem_size > 1 && (view_idx % h->elem_size) != 0)
      atomic_throw("java/lang/IllegalStateException", "misaligned access");
    switch (op) {
      case 1: case 2: case 3: case 4:
        res = vh_view_load(bp, type, little);
        break;
      case 5: case 6: case 7: case 8:
        vh_view_store(bp, type, vals[0], little);
        break;
      case 9: case 10: case 11: {
        int64_t old = vh_view_load(bp, type, little);
        vh_view_store(bp, type, vals[0], little);
        res = old;
        break;
      }
      case 12: case 13: case 14: case 15: case 16: {
        int64_t old = vh_view_load(bp, type, little);
        res = old == vh_normalize(type, vals[0]) ? 1 : 0;
        if (res) vh_view_store(bp, type, vals[1], little);
        break;
      }
      case 17: case 18: case 19: {
        int64_t old = vh_view_load(bp, type, little);
        if (old == vh_normalize(type, vals[0]))
          vh_view_store(bp, type, vals[1], little);
        res = old;
        break;
      }
      case 20: case 21: case 22: {
        int64_t old = vh_view_load(bp, type, little);
        int64_t next = vh_add_value(type, old, vals[0]);
        vh_view_store(bp, type, next, little);
        res = old;
        break;
      }
      case 23: case 24: case 25:
      case 26: case 27: case 28:
      case 29: case 30: case 31: {
        int64_t old = vh_view_load(bp, type, little);
        int64_t next = vh_bitwise_value(type, old, vals[0], bitop);
        vh_view_store(bp, type, next, little);
        res = old;
        break;
      }
      default:
        atomic_throw("java/lang/UnsupportedOperationException", "VarHandle access mode");
    }
    if (ret == 'V' || (op >= 5 && op <= 8)) return 0;
    if (op >= 12 && op <= 16)
      return jc_mh_varhandle_convert_return("Z", rbuf, res ? 1 : 0);
    return jc_mh_varhandle_convert_return(h->value_desc, rbuf, res);
  }

  switch (op) {
    case 1: case 2: case 3: case 4: /* get modes */
      if (static_ref)
        res = jc_ref_slot_get((const int64_t *)ptr, op == 2 || op == 4);
      else
        res = h->kind == VH_KIND_ARRAY ? vh_array_load(ptr, type) : vh_field_load(ptr, type);
      break;
    case 5: case 6: case 7: case 8: /* set modes */
      if (static_ref) {
        jc_ref_slot_set((int64_t *)ptr, vals[0], op == 6 || op == 8);
      } else if (h->kind == VH_KIND_ARRAY) {
        vh_array_store(ptr, type, vals[0]);
      } else {
        vh_field_store(ptr, type, vals[0]);
      }
      break;
    case 9: case 10: case 11: /* getAndSet */
      if (static_ref) {
        res = jc_ref_slot_exchange((int64_t *)ptr, vals[0]);
      } else if (h->kind == VH_KIND_ARRAY) {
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
      if (static_ref)
        res = jc_ref_slot_cas((int64_t *)ptr, vals[0], vals[1], NULL);
      else if (h->kind == VH_KIND_ARRAY)
        res = vh_array_cas(ptr, type, vals[0], vals[1]);
      else
        res = vh_field_cas(ptr, type, vals[0], vals[1]);
      break;
    case 17: case 18: case 19: /* compareAndExchange modes */
      if (static_ref) {
        int64_t old = 0;
        jc_ref_slot_cas((int64_t *)ptr, vals[0], vals[1], &old);
        res = old;
      } else if (h->kind == VH_KIND_ARRAY) {
        for (;;) {
          int64_t old = vh_array_load(ptr, type);
          if (old == vals[0]) {
            if (vh_array_cas(ptr, type, old, vals[1])) { res = old; break; }
          } else {
            res = old;
            break;
          }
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

  if (ret == 'V' || (op >= 5 && op <= 8)) return 0;
  if (op >= 12 && op <= 16)
    return jc_mh_varhandle_convert_return("Z", rbuf, res ? 1 : 0);
  return jc_mh_varhandle_convert_return(h->value_desc, rbuf, res);
}

void jc_varhandle_fence(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }

int64_t jc_byteorder_native(void) {
  uint16_t probe = 1;
  return jc_byteorder_const((*(uint8_t *)&probe) ? 1 : 0);
}

int64_t jc_varhandle_invoke_mode(int64_t o, int64_t a0, int64_t a1, int64_t a2,
                                 int64_t a3, int64_t a4, int64_t a5, int64_t a6,
                                 int64_t a7, int32_t op, const char *desc, int32_t exact) {
  jc_varhandle *h = vh_of(o);
  if (desc == NULL) atomic_throw("java/lang/invoke/WrongMethodTypeException", "missing descriptor");
  if (exact) {
    char *expected = vh_access_mode_desc(h, op);
    if (expected == NULL || strcmp(expected, desc) != 0)
      atomic_throw("java/lang/invoke/WrongMethodTypeException", "invoker type mismatch");
  }
  return jc_varhandle_op(o, a0, a1, a2, a3, a4, a5, a6, a7, op, desc);
}
