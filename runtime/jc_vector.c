/* jdk.incubator.vector Vector API runtime surface. */
#include "jc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define VK_BYTE 0
#define VK_SHORT 1
#define VK_INT 2
#define VK_LONG 3
#define VK_FLOAT 4
#define VK_DOUBLE 5

#define VOP_NOT 1
#define VOP_ZOMO 2
#define VOP_ABS 3
#define VOP_NEG 4
#define VOP_BIT_COUNT 5
#define VOP_TRAILING_ZEROS_COUNT 6
#define VOP_LEADING_ZEROS_COUNT 7
#define VOP_REVERSE 8
#define VOP_REVERSE_BYTES 9
#define VOP_SIN 10
#define VOP_COS 11
#define VOP_TAN 12
#define VOP_ASIN 13
#define VOP_ACOS 14
#define VOP_ATAN 15
#define VOP_EXP 16
#define VOP_LOG 17
#define VOP_LOG10 18
#define VOP_SQRT 19
#define VOP_CBRT 20
#define VOP_SINH 21
#define VOP_COSH 22
#define VOP_TANH 23
#define VOP_EXPM1 24
#define VOP_LOG1P 25
#define VOP_ADD 30
#define VOP_SUB 31
#define VOP_MUL 32
#define VOP_DIV 33
#define VOP_MIN 34
#define VOP_MAX 35
#define VOP_FIRST_NONZERO 36
#define VOP_AND 37
#define VOP_AND_NOT 38
#define VOP_OR 39
#define VOP_XOR 40
#define VOP_LSHL 41
#define VOP_ASHR 42
#define VOP_LSHR 43
#define VOP_ROL 44
#define VOP_ROR 45
#define VOP_COMPRESS_BITS 46
#define VOP_EXPAND_BITS 47
#define VOP_ATAN2 48
#define VOP_POW 49
#define VOP_HYPOT 50
#define VOP_BITWISE_BLEND 60
#define VOP_FMA 61
#define VOP_IS_DEFAULT 70
#define VOP_IS_NEGATIVE 71
#define VOP_IS_FINITE 72
#define VOP_IS_NAN 73
#define VOP_IS_INFINITE 74
#define VOP_EQ 80
#define VOP_NE 81
#define VOP_LT 82
#define VOP_LE 83
#define VOP_GT 84
#define VOP_GE 85
#define VOP_UNSIGNED_LT 86
#define VOP_UNSIGNED_LE 87
#define VOP_UNSIGNED_GT 88
#define VOP_UNSIGNED_GE 89

typedef struct jc_vvector {
  jc_class *klass;
  int32_t kind;
  int32_t lanes;
  int32_t bits;
  int32_t _pad;
  uint8_t data[64];
} jc_vvector;

typedef struct jc_vspecies {
  jc_class *klass;
  int32_t kind;
  int32_t lanes;
  int32_t bits;
  int32_t _pad;
} jc_vspecies;

typedef struct jc_vmask {
  jc_class *klass;
  int32_t kind;
  int32_t lanes;
  uint64_t bits;
} jc_vmask;

typedef struct jc_vop {
  jc_class *klass;
  int32_t code;
  int32_t _pad;
  char name[32];
} jc_vop;

static const char *kind_prim_name(int kind) {
  switch (kind) {
    case VK_BYTE: return "byte";
    case VK_SHORT: return "short";
    case VK_INT: return "int";
    case VK_LONG: return "long";
    case VK_FLOAT: return "float";
    case VK_DOUBLE: return "double";
  }
  return "int";
}

static const char *kind_class_name(int kind) {
  switch (kind) {
    case VK_BYTE: return "jdk/incubator/vector/ByteVector";
    case VK_SHORT: return "jdk/incubator/vector/ShortVector";
    case VK_INT: return "jdk/incubator/vector/IntVector";
    case VK_LONG: return "jdk/incubator/vector/LongVector";
    case VK_FLOAT: return "jdk/incubator/vector/FloatVector";
    case VK_DOUBLE: return "jdk/incubator/vector/DoubleVector";
  }
  return "jdk/incubator/vector/IntVector";
}

static int32_t kind_size(int kind) {
  switch (kind) {
    case VK_BYTE: return 1;
    case VK_SHORT: return 2;
    case VK_INT: return 4;
    case VK_LONG: return 8;
    case VK_FLOAT: return 4;
    case VK_DOUBLE: return 8;
  }
  return 4;
}

static int32_t kind_bits(int kind) { return kind_size(kind) * 8; }

static int32_t kind_lanes(int kind, int32_t bits) {
  int32_t n = bits / kind_bits(kind);
  if (n < 1) n = 1;
  if (n > 64) n = 64;
  return n;
}

static jc_class *vector_class_for_kind(int kind) {
  jc_class *k = jc_class_for_name(kind_class_name(kind));
  if (k == NULL) k = jc_class_for_name("jdk/incubator/vector/Vector");
  return k;
}

static jc_class *mask_class(void) {
  jc_class *k = jc_class_for_name("jdk/incubator/vector/AbstractMask");
  if (k == NULL) k = jc_class_for_name("jdk/incubator/vector/VectorMask");
  return k;
}

static jc_class *species_class(void) {
  jc_class *k = jc_class_for_name("jdk/incubator/vector/AbstractSpecies");
  if (k == NULL) k = jc_class_for_name("jdk/incubator/vector/VectorSpecies");
  return k;
}

static void throw_iae(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
}
static void throw_ioobe(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), msg);
}
static void throw_arith(void) {
  jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "/ by zero");
}
static void throw_cce(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), msg);
}

static int64_t str_utf8(int64_t s, char *out, size_t cap) {
  if (cap == 0) return 0;
  out[0] = 0;
  if (s == 0) return 0;
  jc_string *str = (jc_string *)(intptr_t)s;
  size_t n = (size_t)str->length;
  if (n >= cap) n = cap - 1;
  for (size_t i = 0; i < n; i++) out[i] = (char)(str->chars[i] & 0x7f);
  out[n] = 0;
  return (int64_t)n;
}

static int kind_from_class_name(const char *n) {
  if (n == NULL) return -1;
  if (strcmp(n, "byte") == 0 || strcmp(n, "java/lang/Byte") == 0) return VK_BYTE;
  if (strcmp(n, "short") == 0 || strcmp(n, "java/lang/Short") == 0) return VK_SHORT;
  if (strcmp(n, "int") == 0 || strcmp(n, "java/lang/Integer") == 0) return VK_INT;
  if (strcmp(n, "long") == 0 || strcmp(n, "java/lang/Long") == 0) return VK_LONG;
  if (strcmp(n, "float") == 0 || strcmp(n, "java/lang/Float") == 0) return VK_FLOAT;
  if (strcmp(n, "double") == 0 || strcmp(n, "java/lang/Double") == 0) return VK_DOUBLE;
  return -1;
}

static float bits_f(int64_t b) {
  uint32_t u = (uint32_t)b;
  float f;
  memcpy(&f, &u, 4);
  return f;
}
static int64_t f_bits(float f) {
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}
static double bits_d(int64_t b) {
  uint64_t u = (uint64_t)b;
  double d;
  memcpy(&d, &u, 8);
  return d;
}
static int64_t d_bits(double d) {
  uint64_t u;
  memcpy(&u, &d, 8);
  return (int64_t)u;
}

static int64_t sign_extend(uint64_t v, int width) {
  if (width >= 64) return (int64_t)v;
  uint64_t m = 1ULL << (width - 1);
  uint64_t mask = (width == 64) ? ~0ULL : ((1ULL << width) - 1);
  v &= mask;
  return (int64_t)((v ^ m) - m);
}

static uint64_t width_mask(int width) {
  if (width >= 64) return ~0ULL;
  return (1ULL << width) - 1;
}

/* ------------------------------------------------------------ species */

int64_t jc_vector_shape_const(int32_t ordinal);

static jc_vspecies *species_cache[6][5];

static int bits_index(int32_t bits) {
  switch (bits) {
    case 64: return 0;
    case 128: return 1;
    case 256: return 2;
    default: return 3;
  }
}

static jc_vspecies *species_make(int kind, int32_t bits) {
  if (kind < 0 || kind > 5) kind = VK_INT;
  if (bits != 64 && bits != 128 && bits != 256 && bits != 512) bits = 512;
  int bi = bits_index(bits);
  if (species_cache[kind][bi] != NULL) return species_cache[kind][bi];
  jc_vspecies *s = (jc_vspecies *)jc_alloc(species_class());
  memset(s, 0, sizeof(*s));
  s->klass = species_class();
  s->kind = kind;
  s->bits = bits;
  s->lanes = kind_lanes(kind, bits);
  species_cache[kind][bi] = s;
  return s;
}

int64_t jc_vector_species_const(int32_t kind, int32_t bits) {
  return (int64_t)(intptr_t)species_make(kind, bits);
}

int32_t jc_vector_element_size_class(int64_t cls) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  int kind = k ? kind_from_class_name(k->name) : -1;
  if (kind < 0) throw_iae("not a vector element type");
  return kind_bits(kind);
}

int64_t jc_vector_species_of(int64_t cls, int64_t shape_obj) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  int kind = k ? kind_from_class_name(k->name) : -1;
  if (kind < 0) throw_iae("unsupported vector element type");
  int ord = 3;
  if (shape_obj != 0) ord = ((jc_enum *)(intptr_t)shape_obj)->ordinal;
  int bits = 512;
  switch (ord) {
    case 0: bits = 64; break;
    case 1: bits = 128; break;
    case 2: bits = 256; break;
    case 3: bits = 512; break;
    case 4: bits = 512; break;
  }
  return (int64_t)(intptr_t)species_make(kind, bits);
}

int64_t jc_vector_species_of_largest(int64_t cls) {
  return jc_vector_species_of(cls, jc_vector_shape_const(3));
}
int64_t jc_vector_species_of_preferred(int64_t cls) {
  return jc_vector_species_of(cls, jc_vector_shape_const(3));
}

static jc_vspecies *as_species(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_vspecies *)(intptr_t)o;
}

int32_t jc_vector_species_length(int64_t s) { return as_species(s)->lanes; }
int32_t jc_vector_species_element_size(int64_t s) { return kind_bits(as_species(s)->kind); }
int32_t jc_vector_species_bits(int64_t s) { return as_species(s)->bits; }
int32_t jc_vector_species_bytes(int64_t s) { return as_species(s)->bits / 8; }

int64_t jc_vector_species_element_type(int64_t s) {
  jc_vspecies *sp = as_species(s);
  jc_class *k = jc_class_for_name(kind_prim_name(sp->kind));
  return (int64_t)(intptr_t)k;
}

int64_t jc_vector_species_vector_type(int64_t s) {
  jc_vspecies *sp = as_species(s);
  return (int64_t)(intptr_t)vector_class_for_kind(sp->kind);
}

int64_t jc_vector_species_mask_type(int64_t s) {
  (void)s;
  return (int64_t)(intptr_t)mask_class();
}

static jc_enum *shape_cache[5];
static const char *shape_names[5] = {"S_64_BIT", "S_128_BIT", "S_256_BIT", "S_512_BIT", "S_Max_BIT"};
static const int32_t shape_bits_table[5] = {64, 128, 256, 512, 512};

int64_t jc_vector_shape_const(int32_t ordinal) {
  if (ordinal < 0 || ordinal > 4) ordinal = 3;
  if (shape_cache[ordinal] != NULL) return (int64_t)(intptr_t)shape_cache[ordinal];
  jc_class *k = jc_class_for_name("jdk/incubator/vector/VectorShape");
  jc_enum *e = (jc_enum *)jc_alloc(k);
  memset(e, 0, sizeof(*e));
  e->klass = k;
  e->name = (jc_string *)(intptr_t)jc_string_from_utf8(shape_names[ordinal], (int32_t)strlen(shape_names[ordinal]));
  e->ordinal = ordinal;
  shape_cache[ordinal] = e;
  return (int64_t)(intptr_t)e;
}

int64_t jc_vector_shape_values(void) {
  jc_class *arrk = jc_class_for_name("[Ljdk/incubator/vector/VectorShape;");
  jc_array *a = (jc_array *)jc_newarray(arrk, 5, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 5; i++) slots[i] = jc_vector_shape_const(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_vector_shape_value_of(int64_t name_str) {
  char buf[64];
  str_utf8(name_str, buf, sizeof buf);
  for (int i = 0; i < 5; i++) {
    if (strcmp(buf, shape_names[i]) == 0) return jc_vector_shape_const(i);
  }
  throw_iae("No enum constant VectorShape");
  return 0;
}

int32_t jc_vector_shape_bits(int64_t shape_obj) {
  if (shape_obj == 0) return 512;
  int ord = ((jc_enum *)(intptr_t)shape_obj)->ordinal;
  if (ord < 0 || ord > 4) ord = 3;
  return shape_bits_table[ord];
}

int64_t jc_vector_shape_for_bits(int32_t bits) {
  if (bits == 64) return jc_vector_shape_const(0);
  if (bits == 128) return jc_vector_shape_const(1);
  if (bits == 256) return jc_vector_shape_const(2);
  if (bits >= 512) return jc_vector_shape_const(3);
  throw_iae("bad vector bit size");
  return 0;
}

int64_t jc_vector_shape_for_index_bits(int32_t elem_bits, int32_t idx_bits) {
  (void)elem_bits;
  return jc_vector_shape_for_bits(idx_bits);
}

int64_t jc_vector_shape_preferred(void) { return jc_vector_shape_const(3); }

int64_t jc_vector_shape_with_lanes(int64_t shape_obj, int64_t cls) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  int kind = k ? kind_from_class_name(k->name) : -1;
  if (kind < 0) throw_iae("unsupported vector element type");
  return (int64_t)(intptr_t)species_make(kind, jc_vector_shape_bits(shape_obj));
}

int64_t jc_vector_shape_to_string(int64_t shape_obj) {
  if (shape_obj == 0) return jc_string_from_utf8("S_Max_BIT", 9);
  int ord = ((jc_enum *)(intptr_t)shape_obj)->ordinal;
  if (ord < 0 || ord > 4) ord = 3;
  return jc_string_from_utf8(shape_names[ord], (int32_t)strlen(shape_names[ord]));
}

int64_t jc_vector_species_shape(int64_t s) {
  jc_vspecies *sp = as_species(s);
  int ord = 3;
  if (sp->bits == 64) ord = 0;
  else if (sp->bits == 128) ord = 1;
  else if (sp->bits == 256) ord = 2;
  return jc_vector_shape_const(ord);
}

int64_t jc_vector_shape_of_vector(int64_t v) {
  jc_vvector *vec = (jc_vvector *)(intptr_t)v;
  int ord = 3;
  if (vec->bits == 64) ord = 0;
  else if (vec->bits == 128) ord = 1;
  else if (vec->bits == 256) ord = 2;
  return jc_vector_shape_const(ord);
}

int32_t jc_vector_loop_bound_i(int64_t s, int32_t n) {
  int32_t len = as_species(s)->lanes;
  if (n < 0) throw_iae("negative length");
  return n - (n % len);
}
int64_t jc_vector_loop_bound_l(int64_t s, int64_t n) {
  int64_t len = as_species(s)->lanes;
  if (n < 0) throw_iae("negative length");
  return n - (n % len);
}

static jc_vmask *mask_alloc(int kind, int32_t lanes, uint64_t bits) {
  jc_vmask *m = (jc_vmask *)jc_alloc(mask_class());
  memset(m, 0, sizeof(*m));
  m->klass = mask_class();
  m->kind = kind;
  m->lanes = lanes;
  if (lanes >= 64) m->bits = bits;
  else m->bits = bits & ((1ULL << lanes) - 1);
  return m;
}

static uint64_t mask_full_bits(int32_t lanes) {
  if (lanes >= 64) return ~0ULL;
  if (lanes <= 0) return 0;
  return (1ULL << lanes) - 1;
}

int64_t jc_vector_species_index_in_range_i(int64_t s, int32_t from, int32_t to) {
  jc_vspecies *sp = as_species(s);
  uint64_t bits = 0;
  for (int i = 0; i < sp->lanes; i++) {
    int64_t idx = (int64_t)from + i;
    if (idx >= 0 && idx < to) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(sp->kind, sp->lanes, bits);
}
int64_t jc_vector_species_index_in_range_l(int64_t s, int64_t from, int64_t to) {
  jc_vspecies *sp = as_species(s);
  uint64_t bits = 0;
  for (int i = 0; i < sp->lanes; i++) {
    int64_t idx = from + i;
    if (idx >= 0 && idx < to) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(sp->kind, sp->lanes, bits);
}

int64_t jc_vector_species_mask_all(int64_t o, int32_t flag) {
  if (o == 0) jc_throw_null();
  jc_vspecies *sp = (jc_vspecies *)(intptr_t)o;
  int32_t lanes = sp->lanes;
  uint64_t bits = flag ? mask_full_bits(lanes) : 0;
  return (int64_t)(intptr_t)mask_alloc(sp->kind, lanes, bits);
}

int64_t jc_vector_species_check(int64_t s, int64_t cls) {
  jc_vspecies *sp = as_species(s);
  jc_class *k = (jc_class *)(intptr_t)cls;
  int kind = k ? kind_from_class_name(k->name) : -1;
  if (kind != sp->kind) throw_cce("species element type mismatch");
  return s;
}

int32_t jc_vector_species_part_limit(int64_t s, int64_t other, int32_t lanewise) {
  (void)s; (void)other; (void)lanewise;
  return 1;
}

int64_t jc_vector_species_with_lanes(int64_t s, int64_t cls) {
  jc_vspecies *sp = as_species(s);
  jc_class *k = (jc_class *)(intptr_t)cls;
  int kind = k ? kind_from_class_name(k->name) : -1;
  if (kind < 0) throw_iae("unsupported vector element type");
  return (int64_t)(intptr_t)species_make(kind, sp->bits);
}

int64_t jc_vector_species_with_shape(int64_t s, int64_t shape_obj) {
  jc_vspecies *sp = as_species(s);
  return (int64_t)(intptr_t)species_make(sp->kind, jc_vector_shape_bits(shape_obj));
}

int64_t jc_vector_species_check_value(int64_t s, int64_t v) {
  (void)s;
  return v;
}

int64_t jc_vector_species_to_string(int64_t s) {
  jc_vspecies *sp = as_species(s);
  char buf[128];
  snprintf(buf, sizeof buf, "Species[%s, %d, S_%d_BIT]", kind_prim_name(sp->kind), sp->lanes, sp->bits);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

int32_t jc_vector_species_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_vspecies *sa = (jc_vspecies *)(intptr_t)a;
  jc_vspecies *sb = (jc_vspecies *)(intptr_t)b;
  return sa->kind == sb->kind && sa->lanes == sb->lanes && sa->bits == sb->bits;
}

int32_t jc_vector_species_hash_code(int64_t s) {
  jc_vspecies *sp = as_species(s);
  return (sp->kind * 31 + sp->lanes) * 31 + sp->bits;
}

/* ------------------------------------------------------------- vectors */

static jc_vvector *vec_alloc(jc_class *klass, int kind, int32_t lanes, int32_t bits) {
  if (klass == NULL) klass = vector_class_for_kind(kind);
  jc_vvector *v = (jc_vvector *)jc_alloc(klass);
  memset(v, 0, sizeof(*v));
  v->klass = klass;
  v->kind = kind;
  v->lanes = lanes;
  v->bits = bits;
  return v;
}

static jc_vvector *as_vec(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_vvector *)(intptr_t)o;
}

static int64_t vec_lane_bits(const jc_vvector *v, int i) {
  const uint8_t *p = v->data + (size_t)i * (size_t)kind_size(v->kind);
  switch (v->kind) {
    case VK_BYTE: { int8_t x; memcpy(&x, p, 1); return (int64_t)x; }
    case VK_SHORT: { int16_t x; memcpy(&x, p, 2); return (int64_t)x; }
    case VK_INT: { int32_t x; memcpy(&x, p, 4); return (int64_t)x; }
    case VK_LONG: { int64_t x; memcpy(&x, p, 8); return x; }
    case VK_FLOAT: { uint32_t x; memcpy(&x, p, 4); return (int64_t)x; }
    case VK_DOUBLE: { uint64_t x; memcpy(&x, p, 8); return (int64_t)x; }
  }
  return 0;
}

static void vec_set_lane_bits(jc_vvector *v, int i, int64_t bits) {
  uint8_t *p = v->data + (size_t)i * (size_t)kind_size(v->kind);
  switch (v->kind) {
    case VK_BYTE: { int8_t x = (int8_t)bits; memcpy(p, &x, 1); break; }
    case VK_SHORT: { int16_t x = (int16_t)bits; memcpy(p, &x, 2); break; }
    case VK_INT: { int32_t x = (int32_t)bits; memcpy(p, &x, 4); break; }
    case VK_LONG: { int64_t x = bits; memcpy(p, &x, 8); break; }
    case VK_FLOAT: { uint32_t x = (uint32_t)bits; memcpy(p, &x, 4); break; }
    case VK_DOUBLE: { uint64_t x = (uint64_t)bits; memcpy(p, &x, 8); break; }
  }
}

/* Convert a scalar to lane bits. is_bits means the scalar already carries
   float/double bit patterns (Java float/double on the stack). */
static int64_t scalar_to_bits(int kind, int64_t x, int is_bits) {
  switch (kind) {
    case VK_BYTE: return (int64_t)(int8_t)x;
    case VK_SHORT: return (int64_t)(int16_t)x;
    case VK_INT: return (int64_t)(int32_t)x;
    case VK_LONG: return x;
    case VK_FLOAT:
      if (is_bits) return (int64_t)(uint32_t)x;
      return f_bits((float)x);
    case VK_DOUBLE:
      if (is_bits) return x;
      return d_bits((double)x);
  }
  return x;
}

static jc_vvector *vec_broadcast(jc_class *klass, int kind, int32_t lanes, int32_t bits, int64_t scalar_bits) {
  jc_vvector *v = vec_alloc(klass, kind, lanes, bits);
  for (int i = 0; i < lanes; i++) vec_set_lane_bits(v, i, scalar_bits);
  return v;
}

int64_t jc_vector_zero(int64_t species, jc_class *cls) {
  jc_vspecies *sp = as_species(species);
  jc_class *k = cls ? cls : vector_class_for_kind(sp->kind);
  jc_vvector *v = vec_alloc(k, sp->kind, sp->lanes, sp->bits);
  return (int64_t)(intptr_t)v;
}

int64_t jc_vector_species_zero(int64_t species) {
  return jc_vector_zero(species, vector_class_for_kind(as_species(species)->kind));
}

int64_t jc_vector_broadcast_static32(int64_t species, int32_t scalar, jc_class *cls) {
  jc_vspecies *sp = as_species(species);
  int kind = sp->kind;
  int64_t x = scalar;
  int64_t b = scalar_to_bits(kind, x, kind == VK_FLOAT || kind == VK_DOUBLE);
  return (int64_t)(intptr_t)vec_broadcast(cls ? cls : vector_class_for_kind(kind), kind, sp->lanes, sp->bits, b);
}
int64_t jc_vector_broadcast_static64(int64_t species, int64_t scalar, jc_class *cls) {
  jc_vspecies *sp = as_species(species);
  int kind = sp->kind;
  int is_bits = (kind == VK_FLOAT || kind == VK_DOUBLE);
  int64_t b = scalar_to_bits(kind, scalar, is_bits);
  return (int64_t)(intptr_t)vec_broadcast(cls ? cls : vector_class_for_kind(kind), kind, sp->lanes, sp->bits, b);
}
int64_t jc_vector_broadcast_static_long(int64_t species, int64_t scalar, jc_class *cls) {
  jc_vspecies *sp = as_species(species);
  int kind = sp->kind;
  int64_t b = scalar_to_bits(kind, scalar, 0);
  return (int64_t)(intptr_t)vec_broadcast(cls ? cls : vector_class_for_kind(kind), kind, sp->lanes, sp->bits, b);
}
int64_t jc_vector_species_broadcast(int64_t species, int64_t scalar) {
  jc_vspecies *sp = as_species(species);
  int kind = sp->kind;
  int64_t b = scalar_to_bits(kind, scalar, 0);
  return (int64_t)(intptr_t)vec_broadcast(vector_class_for_kind(kind), kind, sp->lanes, sp->bits, b);
}

int64_t jc_vector_broadcast_inst32(int64_t v, int32_t scalar) {
  jc_vvector *vec = as_vec(v);
  int kind = vec->kind;
  int64_t b = scalar_to_bits(kind, scalar, kind == VK_FLOAT || kind == VK_DOUBLE);
  return (int64_t)(intptr_t)vec_broadcast(vec->klass, kind, vec->lanes, vec->bits, b);
}
int64_t jc_vector_broadcast_inst64(int64_t v, int64_t scalar) {
  jc_vvector *vec = as_vec(v);
  int kind = vec->kind;
  int is_bits = (kind == VK_FLOAT || kind == VK_DOUBLE);
  int64_t b = scalar_to_bits(kind, scalar, is_bits);
  return (int64_t)(intptr_t)vec_broadcast(vec->klass, kind, vec->lanes, vec->bits, b);
}
int64_t jc_vector_broadcast_long_inst(int64_t v, int64_t scalar) {
  jc_vvector *vec = as_vec(v);
  int kind = vec->kind;
  int64_t b = scalar_to_bits(kind, scalar, 0);
  return (int64_t)(intptr_t)vec_broadcast(vec->klass, kind, vec->lanes, vec->bits, b);
}

int64_t jc_vector_species_of_vector(int64_t v) {
  jc_vvector *vec = as_vec(v);
  return (int64_t)(intptr_t)species_make(vec->kind, vec->bits);
}
int64_t jc_vector_element_type(int64_t v) {
  jc_vvector *vec = as_vec(v);
  return (int64_t)(intptr_t)jc_class_for_name(kind_prim_name(vec->kind));
}
int32_t jc_vector_element_size(int64_t v) { return kind_bits(as_vec(v)->kind); }
int32_t jc_vector_length(int64_t v) { return as_vec(v)->lanes; }
int32_t jc_vector_bit_size(int64_t v) { return as_vec(v)->bits; }
int32_t jc_vector_byte_size(int64_t v) { return as_vec(v)->bits / 8; }

int64_t jc_vector_mask_all(int64_t o, int32_t flag) {
  if (o == 0) jc_throw_null();
  jc_vvector *v = (jc_vvector *)(intptr_t)o;
  return (int64_t)(intptr_t)mask_alloc(v->kind, v->lanes, flag ? mask_full_bits(v->lanes) : 0);
}

/* ------------------------------------------------------------ operators */

typedef struct { const char *name; int code; } op_entry;
static const op_entry op_table[] = {
  {"NOT", VOP_NOT}, {"ZOMO", VOP_ZOMO}, {"ABS", VOP_ABS}, {"NEG", VOP_NEG},
  {"BIT_COUNT", VOP_BIT_COUNT}, {"TRAILING_ZEROS_COUNT", VOP_TRAILING_ZEROS_COUNT},
  {"LEADING_ZEROS_COUNT", VOP_LEADING_ZEROS_COUNT}, {"REVERSE", VOP_REVERSE},
  {"REVERSE_BYTES", VOP_REVERSE_BYTES}, {"SIN", VOP_SIN}, {"COS", VOP_COS},
  {"TAN", VOP_TAN}, {"ASIN", VOP_ASIN}, {"ACOS", VOP_ACOS}, {"ATAN", VOP_ATAN},
  {"EXP", VOP_EXP}, {"LOG", VOP_LOG}, {"LOG10", VOP_LOG10}, {"SQRT", VOP_SQRT},
  {"CBRT", VOP_CBRT}, {"SINH", VOP_SINH}, {"COSH", VOP_COSH}, {"TANH", VOP_TANH},
  {"EXPM1", VOP_EXPM1}, {"LOG1P", VOP_LOG1P}, {"ADD", VOP_ADD}, {"SUB", VOP_SUB},
  {"MUL", VOP_MUL}, {"DIV", VOP_DIV}, {"MIN", VOP_MIN}, {"MAX", VOP_MAX},
  {"FIRST_NONZERO", VOP_FIRST_NONZERO}, {"AND", VOP_AND}, {"AND_NOT", VOP_AND_NOT},
  {"OR", VOP_OR}, {"XOR", VOP_XOR}, {"LSHL", VOP_LSHL}, {"ASHR", VOP_ASHR},
  {"LSHR", VOP_LSHR}, {"ROL", VOP_ROL}, {"ROR", VOP_ROR},
  {"COMPRESS_BITS", VOP_COMPRESS_BITS}, {"EXPAND_BITS", VOP_EXPAND_BITS},
  {"ATAN2", VOP_ATAN2}, {"POW", VOP_POW}, {"HYPOT", VOP_HYPOT},
  {"BITWISE_BLEND", VOP_BITWISE_BLEND}, {"FMA", VOP_FMA},
  {"IS_DEFAULT", VOP_IS_DEFAULT}, {"IS_NEGATIVE", VOP_IS_NEGATIVE},
  {"IS_FINITE", VOP_IS_FINITE}, {"IS_NAN", VOP_IS_NAN}, {"IS_INFINITE", VOP_IS_INFINITE},
  {"EQ", VOP_EQ}, {"NE", VOP_NE}, {"LT", VOP_LT}, {"LE", VOP_LE},
  {"GT", VOP_GT}, {"GE", VOP_GE}, {"UNSIGNED_LT", VOP_UNSIGNED_LT},
  {"UNSIGNED_LE", VOP_UNSIGNED_LE}, {"UNSIGNED_GT", VOP_UNSIGNED_GT},
  {"UNSIGNED_GE", VOP_UNSIGNED_GE},
};

static int op_code_from_name(const char *name) {
  for (size_t i = 0; i < sizeof(op_table) / sizeof(op_table[0]); i++) {
    if (strcmp(name, op_table[i].name) == 0) return op_table[i].code;
  }
  return 0;
}

static jc_vop *op_cache[160];
static int32_t op_cache_count;

int64_t jc_vector_op_const(const char *name) {
  if (name == NULL) name = "";
  for (int32_t i = 0; i < op_cache_count; i++) {
    if (strcmp(op_cache[i]->name, name) == 0) return (int64_t)(intptr_t)op_cache[i];
  }
  jc_class *k = jc_class_for_name("jdk/incubator/vector/VectorOperators$OperatorImpl");
  jc_vop *op = (jc_vop *)jc_alloc(k);
  memset(op, 0, sizeof(*op));
  op->klass = k;
  snprintf(op->name, sizeof op->name, "%s", name);
  op->code = op_code_from_name(name);
  if (op_cache_count < 160) op_cache[op_cache_count++] = op;
  return (int64_t)(intptr_t)op;
}

static jc_vop *as_op(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_vop *)(intptr_t)o;
}
int64_t jc_vector_op_name(int64_t o) {
  jc_vop *op = as_op(o);
  return jc_string_from_utf8(op->name, (int32_t)strlen(op->name));
}
int64_t jc_vector_op_operator_name(int64_t o) {
  jc_vop *op = as_op(o);
  const char *s = op->name;
  switch (op->code) {
    case VOP_NOT: s = "~"; break;
    case VOP_ABS: s = "abs"; break;
    case VOP_NEG: s = "-"; break;
    case VOP_ADD: s = "+"; break;
    case VOP_SUB: s = "-"; break;
    case VOP_MUL: s = "*"; break;
    case VOP_DIV: s = "/"; break;
    case VOP_MIN: s = "min"; break;
    case VOP_MAX: s = "max"; break;
    case VOP_AND: s = "&"; break;
    case VOP_AND_NOT: s = "&~"; break;
    case VOP_OR: s = "|"; break;
    case VOP_XOR: s = "^"; break;
    case VOP_EQ: s = "=="; break;
    case VOP_NE: s = "!="; break;
    case VOP_LT: s = "<"; break;
    case VOP_LE: s = "<="; break;
    case VOP_GT: s = ">"; break;
    case VOP_GE: s = ">="; break;
  }
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}
int64_t jc_vector_op_to_string(int64_t o) { return jc_vector_op_name(o); }
int32_t jc_vector_op_arity(int64_t o) {
  int c = as_op(o)->code;
  if (c >= VOP_SIN && c <= VOP_LOG1P) return 1;
  if (c == VOP_NOT || c == VOP_ZOMO || c == VOP_ABS || c == VOP_NEG || c == VOP_BIT_COUNT ||
      c == VOP_TRAILING_ZEROS_COUNT || c == VOP_LEADING_ZEROS_COUNT || c == VOP_REVERSE || c == VOP_REVERSE_BYTES)
    return 1;
  if (c >= VOP_IS_DEFAULT && c <= VOP_IS_INFINITE) return 1;
  if (c == VOP_BITWISE_BLEND || c == VOP_FMA) return 3;
  return 2;
}

/* ------------------------------------------------------------ arithmetic */

static int64_t fp_min(int kind, int64_t ab, int64_t bb) {
  if (kind == VK_FLOAT) {
    float a = bits_f(ab), b = bits_f(bb);
    if (isnan(a) || isnan(b)) return f_bits(NAN);
    if (a == 0.0f && b == 0.0f) return f_bits(signbit(a) || signbit(b) ? -0.0f : 0.0f);
    return f_bits(a < b ? a : b);
  }
  double a = bits_d(ab), b = bits_d(bb);
  if (isnan(a) || isnan(b)) return d_bits(NAN);
  if (a == 0.0 && b == 0.0) return d_bits(signbit(a) || signbit(b) ? -0.0 : 0.0);
  return d_bits(a < b ? a : b);
}
static int64_t fp_max(int kind, int64_t ab, int64_t bb) {
  if (kind == VK_FLOAT) {
    float a = bits_f(ab), b = bits_f(bb);
    if (isnan(a) || isnan(b)) return f_bits(NAN);
    if (a == 0.0f && b == 0.0f) return f_bits(signbit(a) && signbit(b) ? -0.0f : 0.0f);
    return f_bits(a > b ? a : b);
  }
  double a = bits_d(ab), b = bits_d(bb);
  if (isnan(a) || isnan(b)) return d_bits(NAN);
  if (a == 0.0 && b == 0.0) return d_bits(signbit(a) && signbit(b) ? -0.0 : 0.0);
  return d_bits(a > b ? a : b);
}

static uint64_t rotate_left_width(uint64_t v, int s, int width) {
  uint64_t mask = width_mask(width);
  v &= mask;
  s &= (width - 1);
  if (s == 0) return v;
  return ((v << s) | (v >> (width - s))) & mask;
}
static uint64_t rotate_right_width(uint64_t v, int s, int width) {
  uint64_t mask = width_mask(width);
  v &= mask;
  s &= (width - 1);
  if (s == 0) return v;
  return ((v >> s) | (v << (width - s))) & mask;
}

static int64_t binary_lane_bits(int kind, int64_t ab, int64_t bb, int op) {
  if (kind == VK_FLOAT || kind == VK_DOUBLE) {
    if (kind == VK_FLOAT) {
      float a = bits_f(ab), b = bits_f(bb), r = 0;
      switch (op) {
        case VOP_ADD: r = a + b; break;
        case VOP_SUB: r = a - b; break;
        case VOP_MUL: r = a * b; break;
        case VOP_DIV: r = a / b; break;
        case VOP_MIN: return fp_min(kind, ab, bb);
        case VOP_MAX: return fp_max(kind, ab, bb);
        case VOP_POW: r = powf(a, b); break;
        case VOP_ATAN2: r = atan2f(a, b); break;
        case VOP_HYPOT: r = hypotf(a, b); break;
        case VOP_FIRST_NONZERO: return ab != 0 ? ab : bb;
        default: r = a; break;
      }
      return f_bits(r);
    }
    double a = bits_d(ab), b = bits_d(bb), r = 0;
    switch (op) {
      case VOP_ADD: r = a + b; break;
      case VOP_SUB: r = a - b; break;
      case VOP_MUL: r = a * b; break;
      case VOP_DIV: r = a / b; break;
      case VOP_MIN: return fp_min(kind, ab, bb);
      case VOP_MAX: return fp_max(kind, ab, bb);
      case VOP_POW: r = pow(a, b); break;
      case VOP_ATAN2: r = atan2(a, b); break;
      case VOP_HYPOT: r = hypot(a, b); break;
      case VOP_FIRST_NONZERO: return ab != 0 ? ab : bb;
      default: r = a; break;
    }
    return d_bits(r);
  }
  int width = kind_bits(kind);
  int64_t a = sign_extend((uint64_t)ab, width);
  int64_t b = sign_extend((uint64_t)bb, width);
  uint64_t ua = (uint64_t)a & width_mask(width);
  uint64_t ub = (uint64_t)b & width_mask(width);
  switch (op) {
    case VOP_ADD: return (int64_t)((uint64_t)a + (uint64_t)b);
    case VOP_SUB: return (int64_t)((uint64_t)a - (uint64_t)b);
    case VOP_MUL: return (int64_t)((uint64_t)a * (uint64_t)b);
    case VOP_DIV:
      if (b == 0) { throw_arith(); return 0; }
      if (b == -1) return (int64_t)(0ULL - (uint64_t)a);
      return a / b;
    case VOP_MIN: return a < b ? a : b;
    case VOP_MAX: return a > b ? a : b;
    case VOP_FIRST_NONZERO: return a != 0 ? a : b;
    case VOP_AND: return (int64_t)(ua & ub);
    case VOP_AND_NOT: return (int64_t)(ua & ~ub);
    case VOP_OR: return (int64_t)(ua | ub);
    case VOP_XOR: return (int64_t)(ua ^ ub);
    case VOP_LSHL: {
      int s = (int)(ub & (uint64_t)(width - 1));
      return (int64_t)((ua << s) & width_mask(width));
    }
    case VOP_LSHR: {
      int s = (int)(ub & (uint64_t)(width - 1));
      return (int64_t)(ua >> s);
    }
    case VOP_ASHR: {
      int s = (int)(ub & (uint64_t)(width - 1));
      return sign_extend((uint64_t)(a >> s), width);
    }
    case VOP_ROL: return (int64_t)rotate_left_width(ua, (int)ub, width);
    case VOP_ROR: return (int64_t)rotate_right_width(ua, (int)ub, width);
    case VOP_COMPRESS_BITS:
    case VOP_EXPAND_BITS:
      return a;
  }
  return a;
}

static int64_t unary_lane_bits(int kind, int64_t ab, int op) {
  if (kind == VK_FLOAT || kind == VK_DOUBLE) {
    if (op == VOP_NEG) {
      if (kind == VK_FLOAT) return (int64_t)((uint32_t)ab ^ 0x80000000u);
      return (int64_t)((uint64_t)ab ^ 0x8000000000000000ULL);
    }
    if (op == VOP_ABS) {
      if (kind == VK_FLOAT) return (int64_t)((uint32_t)ab & 0x7fffffffu);
      return (int64_t)((uint64_t)ab & 0x7fffffffffffffffULL);
    }
    if (op == VOP_ZOMO) {
      if (kind == VK_FLOAT) { float f = bits_f(ab); return f_bits(f == 0.0f ? 0.0f : f); }
      double d = bits_d(ab); return d_bits(d == 0.0 ? 0.0 : d);
    }
    if (kind == VK_FLOAT) {
      float a = bits_f(ab), r = 0;
      switch (op) {
        case VOP_SIN: r = sinf(a); break;
        case VOP_COS: r = cosf(a); break;
        case VOP_TAN: r = tanf(a); break;
        case VOP_ASIN: r = asinf(a); break;
        case VOP_ACOS: r = acosf(a); break;
        case VOP_ATAN: r = atanf(a); break;
        case VOP_EXP: r = expf(a); break;
        case VOP_LOG: r = logf(a); break;
        case VOP_LOG10: r = log10f(a); break;
        case VOP_SQRT: r = sqrtf(a); break;
        case VOP_CBRT: r = cbrtf(a); break;
        case VOP_SINH: r = sinhf(a); break;
        case VOP_COSH: r = coshf(a); break;
        case VOP_TANH: r = tanhf(a); break;
        case VOP_EXPM1: r = expm1f(a); break;
        case VOP_LOG1P: r = log1pf(a); break;
        default: r = a; break;
      }
      return f_bits(r);
    }
    double a = bits_d(ab), r = 0;
    switch (op) {
      case VOP_SIN: r = sin(a); break;
      case VOP_COS: r = cos(a); break;
      case VOP_TAN: r = tan(a); break;
      case VOP_ASIN: r = asin(a); break;
      case VOP_ACOS: r = acos(a); break;
      case VOP_ATAN: r = atan(a); break;
      case VOP_EXP: r = exp(a); break;
      case VOP_LOG: r = log(a); break;
      case VOP_LOG10: r = log10(a); break;
      case VOP_SQRT: r = sqrt(a); break;
      case VOP_CBRT: r = cbrt(a); break;
      case VOP_SINH: r = sinh(a); break;
      case VOP_COSH: r = cosh(a); break;
      case VOP_TANH: r = tanh(a); break;
      case VOP_EXPM1: r = expm1(a); break;
      case VOP_LOG1P: r = log1p(a); break;
      default: r = a; break;
    }
    return d_bits(r);
  }
  int width = kind_bits(kind);
  uint64_t ua = (uint64_t)ab & width_mask(width);
  int64_t a = sign_extend(ua, width);
  switch (op) {
    case VOP_NOT: return (int64_t)(~ua);
    case VOP_ZOMO: return (int64_t)ua;
    case VOP_ABS: return a < 0 ? (int64_t)(0ULL - (uint64_t)a) : a;
    case VOP_NEG: return (int64_t)(0ULL - (uint64_t)a);
    case VOP_BIT_COUNT: return (int64_t)__builtin_popcountll(ua);
    case VOP_TRAILING_ZEROS_COUNT:
      return ua == 0 ? width : (int64_t)__builtin_ctzll(ua);
    case VOP_LEADING_ZEROS_COUNT: {
      uint64_t v = ua << (64 - width);
      return v == 0 ? width : (int64_t)__builtin_clzll(v);
    }
    case VOP_REVERSE: {
      uint64_t r = 0;
      for (int i = 0; i < width; i++) r = (r << 1) | ((ua >> i) & 1ULL);
      return (int64_t)r;
    }
    case VOP_REVERSE_BYTES: {
      uint64_t r = 0;
      int nb = width / 8;
      for (int i = 0; i < nb; i++) r = (r << 8) | ((ua >> (i * 8)) & 0xffULL);
      return (int64_t)r;
    }
  }
  return a;
}

static int test_lane_bits(int kind, int64_t ab, int op) {
  if (kind == VK_FLOAT) {
    float a = bits_f(ab);
    switch (op) {
      case VOP_IS_DEFAULT: return a == 0.0f;
      case VOP_IS_NEGATIVE: return a < 0.0f;
      case VOP_IS_FINITE: return isfinite(a) != 0;
      case VOP_IS_NAN: return isnan(a) != 0;
      case VOP_IS_INFINITE: return isinf(a) != 0;
    }
  } else if (kind == VK_DOUBLE) {
    double a = bits_d(ab);
    switch (op) {
      case VOP_IS_DEFAULT: return a == 0.0;
      case VOP_IS_NEGATIVE: return a < 0.0;
      case VOP_IS_FINITE: return isfinite(a) != 0;
      case VOP_IS_NAN: return isnan(a) != 0;
      case VOP_IS_INFINITE: return isinf(a) != 0;
    }
  } else {
    int width = kind_bits(kind);
    int64_t a = sign_extend((uint64_t)ab, width);
    switch (op) {
      case VOP_IS_DEFAULT: return a == 0;
      case VOP_IS_NEGATIVE: return a < 0;
      case VOP_IS_FINITE: return 1;
      case VOP_IS_NAN: return 0;
      case VOP_IS_INFINITE: return 0;
    }
  }
  return 0;
}

static int compare_lane_bits(int kind, int64_t ab, int64_t bb, int op) {
  if (kind == VK_FLOAT || kind == VK_DOUBLE) {
    int cmp;
    if (kind == VK_FLOAT) {
      float a = bits_f(ab), b = bits_f(bb);
      int un = isnan(a) || isnan(b);
      switch (op) {
        case VOP_EQ: return !un && a == b;
        case VOP_NE: return un || a != b;
        case VOP_LT: return !un && a < b;
        case VOP_LE: return !un && a <= b;
        case VOP_GT: return !un && a > b;
        case VOP_GE: return !un && a >= b;
        case VOP_UNSIGNED_LT: return !un && a < b;
        case VOP_UNSIGNED_LE: return !un && a <= b;
        case VOP_UNSIGNED_GT: return !un && a > b;
        case VOP_UNSIGNED_GE: return !un && a >= b;
      }
    } else {
      double a = bits_d(ab), b = bits_d(bb);
      int un = isnan(a) || isnan(b);
      switch (op) {
        case VOP_EQ: return !un && a == b;
        case VOP_NE: return un || a != b;
        case VOP_LT: return !un && a < b;
        case VOP_LE: return !un && a <= b;
        case VOP_GT: return !un && a > b;
        case VOP_GE: return !un && a >= b;
        case VOP_UNSIGNED_LT: return !un && a < b;
        case VOP_UNSIGNED_LE: return !un && a <= b;
        case VOP_UNSIGNED_GT: return !un && a > b;
        case VOP_UNSIGNED_GE: return !un && a >= b;
      }
    }
    cmp = 0;
    return cmp != 0;
  }
  int width = kind_bits(kind);
  int64_t a = sign_extend((uint64_t)ab, width);
  int64_t b = sign_extend((uint64_t)bb, width);
  uint64_t ua = (uint64_t)ab & width_mask(width);
  uint64_t ub = (uint64_t)bb & width_mask(width);
  switch (op) {
    case VOP_EQ: return a == b;
    case VOP_NE: return a != b;
    case VOP_LT: return a < b;
    case VOP_LE: return a <= b;
    case VOP_GT: return a > b;
    case VOP_GE: return a >= b;
    case VOP_UNSIGNED_LT: return ua < ub;
    case VOP_UNSIGNED_LE: return ua <= ub;
    case VOP_UNSIGNED_GT: return ua > ub;
    case VOP_UNSIGNED_GE: return ua >= ub;
  }
  return 0;
}

static int lane_active(const jc_vmask *m, int i) {
  if (m == NULL) return 1;
  return (int)((m->bits >> i) & 1ULL);
}

int64_t jc_vector_unary(int64_t vp, int64_t maskp, int32_t op) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t r = lane_active(m, i) ? unary_lane_bits(v->kind, a, op) : a;
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

int64_t jc_vector_binary(int64_t vp, int64_t otherp, int64_t maskp, int32_t op) {
  jc_vvector *v = as_vec(vp);
  jc_vvector *o = as_vec(otherp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t b = vec_lane_bits(o, i);
    int64_t r = lane_active(m, i) ? binary_lane_bits(v->kind, a, b, op) : a;
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

int64_t jc_vector_binary_scalar32(int64_t vp, int32_t scalar, int64_t maskp, int32_t op) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  int64_t sb = scalar_to_bits(v->kind, scalar, v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t r = lane_active(m, i) ? binary_lane_bits(v->kind, a, sb, op) : a;
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

int64_t jc_vector_binary_scalar64(int64_t vp, int64_t scalar, int64_t maskp, int32_t op) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  int is_bits = (v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  int64_t sb = scalar_to_bits(v->kind, scalar, is_bits);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t r = lane_active(m, i) ? binary_lane_bits(v->kind, a, sb, op) : a;
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

int64_t jc_vector_ternary(int64_t vp, int64_t ap, int64_t bp, int64_t maskp, int32_t op) {
  jc_vvector *v = as_vec(vp);
  jc_vvector *av = as_vec(ap);
  jc_vvector *bv = as_vec(bp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t x = vec_lane_bits(v, i);
    int64_t a = vec_lane_bits(av, i);
    int64_t b = vec_lane_bits(bv, i);
    int64_t r = x;
    if (lane_active(m, i)) {
      if (op == VOP_BITWISE_BLEND) {
        r = (x & ~b) | (a & b);
      } else if (op == VOP_FMA) {
        if (v->kind == VK_FLOAT) r = f_bits(fmaf(bits_f(x), bits_f(a), bits_f(b)));
        else if (v->kind == VK_DOUBLE) r = d_bits(fma(bits_d(x), bits_d(a), bits_d(b)));
        else r = binary_lane_bits(v->kind, binary_lane_bits(v->kind, x, a, VOP_MUL), b, VOP_ADD);
      } else {
        r = binary_lane_bits(v->kind, x, a, op);
      }
    }
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

int64_t jc_vector_fma_scalar(int64_t vp, int64_t a, int64_t b) {
  jc_vvector *v = as_vec(vp);
  int is_bits = (v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  int64_t ab = scalar_to_bits(v->kind, a, is_bits);
  int64_t bb = scalar_to_bits(v->kind, b, is_bits);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t x = vec_lane_bits(v, i);
    int64_t r;
    if (v->kind == VK_FLOAT) r = f_bits(fmaf(bits_f(x), bits_f(ab), bits_f(bb)));
    else if (v->kind == VK_DOUBLE) r = d_bits(fma(bits_d(x), bits_d(ab), bits_d(bb)));
    else r = binary_lane_bits(v->kind, binary_lane_bits(v->kind, x, ab, VOP_MUL), bb, VOP_ADD);
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

int64_t jc_vector_lanewise_unary(int64_t vp, int64_t opp, int64_t maskp) {
  return jc_vector_unary(vp, maskp, as_op(opp)->code);
}
int64_t jc_vector_lanewise_binary(int64_t vp, int64_t opp, int64_t otherp, int64_t maskp) {
  return jc_vector_binary(vp, otherp, maskp, as_op(opp)->code);
}
int64_t jc_vector_lanewise_binary_scalar32(int64_t vp, int64_t opp, int32_t scalar, int64_t maskp) {
  return jc_vector_binary_scalar32(vp, scalar, maskp, as_op(opp)->code);
}
int64_t jc_vector_lanewise_binary_scalar64(int64_t vp, int64_t opp, int64_t scalar, int64_t maskp) {
  return jc_vector_binary_scalar64(vp, scalar, maskp, as_op(opp)->code);
}
int64_t jc_vector_lanewise_binary_long(int64_t vp, int64_t opp, int64_t scalar, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  int64_t sb = scalar_to_bits(v->kind, scalar, 0);
  int op = as_op(opp)->code;
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t r = lane_active(m, i) ? binary_lane_bits(v->kind, a, sb, op) : a;
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}
int64_t jc_vector_lanewise_ternary(int64_t vp, int64_t opp, int64_t ap, int64_t bp, int64_t maskp) {
  return jc_vector_ternary(vp, ap, bp, maskp, as_op(opp)->code);
}

static int64_t compare_result(int64_t vp, int64_t otherp, int64_t maskp, int op, int scalar, int32_t scalar32, int64_t scalar64, int is_bits) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  uint64_t bits = 0;
  int64_t sb = 0;
  jc_vvector *o = NULL;
  if (scalar) {
    if (scalar32) sb = scalar_to_bits(v->kind, scalar32, is_bits);
    else sb = scalar_to_bits(v->kind, scalar64, is_bits);
  } else {
    o = as_vec(otherp);
  }
  for (int i = 0; i < v->lanes; i++) {
    if (!lane_active(m, i)) continue;
    int64_t a = vec_lane_bits(v, i);
    int64_t b = scalar ? sb : vec_lane_bits(o, i);
    if (compare_lane_bits(v->kind, a, b, op)) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(v->kind, v->lanes, bits);
}

int64_t jc_vector_compare(int64_t vp, int64_t otherp, int64_t maskp, int32_t op) {
  return compare_result(vp, otherp, maskp, op, 0, 0, 0, 0);
}
int64_t jc_vector_compare_scalar32(int64_t vp, int32_t scalar, int64_t maskp, int32_t op) {
  return compare_result(vp, 0, maskp, op, 1, scalar, 0, 0);
}
int64_t jc_vector_compare_scalar64(int64_t vp, int64_t scalar, int64_t maskp, int32_t op) {
  jc_vvector *v = as_vec(vp);
  int is_bits = (v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  return compare_result(vp, 0, maskp, op, 1, 0, scalar, is_bits);
}
int64_t jc_vector_compare_op(int64_t vp, int64_t opp, int64_t otherp, int64_t maskp) {
  return jc_vector_compare(vp, otherp, maskp, as_op(opp)->code);
}
int64_t jc_vector_compare_op_scalar32(int64_t vp, int64_t opp, int32_t scalar, int64_t maskp) {
  return jc_vector_compare_scalar32(vp, scalar, maskp, as_op(opp)->code);
}
int64_t jc_vector_compare_op_scalar64(int64_t vp, int64_t opp, int64_t scalar, int64_t maskp) {
  return jc_vector_compare_scalar64(vp, scalar, maskp, as_op(opp)->code);
}
int64_t jc_vector_compare_op_scalar_long(int64_t vp, int64_t opp, int64_t scalar, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  int64_t sb = scalar_to_bits(v->kind, scalar, 0);
  return compare_result(vp, 0, maskp, as_op(opp)->code, 1, 0, sb, 1);
}

int64_t jc_vector_test(int64_t vp, int64_t opp, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  int op = as_op(opp)->code;
  uint64_t bits = 0;
  for (int i = 0; i < v->lanes; i++) {
    if (!lane_active(m, i)) continue;
    if (test_lane_bits(v->kind, vec_lane_bits(v, i), op)) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(v->kind, v->lanes, bits);
}

int64_t jc_vector_blend_vector(int64_t vp, int64_t otherp, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  jc_vvector *o = as_vec(otherp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t b = vec_lane_bits(o, i);
    vec_set_lane_bits(out, i, lane_active(m, i) ? b : a);
  }
  return (int64_t)(intptr_t)out;
}
int64_t jc_vector_blend_scalar32(int64_t vp, int32_t scalar, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  int64_t sb = scalar_to_bits(v->kind, scalar, v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    vec_set_lane_bits(out, i, lane_active(m, i) ? sb : a);
  }
  return (int64_t)(intptr_t)out;
}
int64_t jc_vector_blend_scalar64(int64_t vp, int64_t scalar, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  int is_bits = (v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  int64_t sb = scalar_to_bits(v->kind, scalar, is_bits);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    vec_set_lane_bits(out, i, lane_active(m, i) ? sb : a);
  }
  return (int64_t)(intptr_t)out;
}
int64_t jc_vector_blend_scalar_long(int64_t vp, int64_t scalar, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  int64_t sb = scalar_to_bits(v->kind, scalar, 0);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    vec_set_lane_bits(out, i, lane_active(m, i) ? sb : a);
  }
  return (int64_t)(intptr_t)out;
}

/* ------------------------------------------------------------ reductions */

static int64_t identity_bits(int kind, int op) {
  if (kind == VK_FLOAT || kind == VK_DOUBLE) {
    switch (op) {
      case VOP_MUL: return kind == VK_FLOAT ? f_bits(1.0f) : d_bits(1.0);
      case VOP_MIN: return kind == VK_FLOAT ? f_bits(INFINITY) : d_bits(INFINITY);
      case VOP_MAX: return kind == VK_FLOAT ? f_bits(-INFINITY) : d_bits(-INFINITY);
      default: return kind == VK_FLOAT ? f_bits(0.0f) : d_bits(0.0);
    }
  }
  int width = kind_bits(kind);
  switch (op) {
    case VOP_MUL: return 1;
    case VOP_AND: return sign_extend(~0ULL, width);
    case VOP_MIN: {
      if (width == 8) return 127;
      if (width == 16) return 32767;
      if (width == 32) return 2147483647LL;
      return INT64_MAX;
    }
    case VOP_MAX: {
      if (width == 8) return -128;
      if (width == 16) return -32768;
      if (width == 32) return -2147483648LL;
      return INT64_MIN;
    }
    default: return 0;
  }
}

static int64_t reduce_bits(jc_vvector *v, int op, uint64_t mbits) {
  int any = 0;
  int64_t acc = identity_bits(v->kind, op);
  for (int i = 0; i < v->lanes; i++) {
    if (!((mbits >> i) & 1ULL)) continue;
    int64_t x = vec_lane_bits(v, i);
    if (!any) {
      if (op == VOP_ADD || op == VOP_MUL || op == VOP_MIN || op == VOP_MAX ||
          op == VOP_AND || op == VOP_OR || op == VOP_XOR || op == VOP_FIRST_NONZERO) {
        acc = x;
        any = 1;
        if (op == VOP_FIRST_NONZERO && x != 0) return x;
        continue;
      }
      any = 1;
    }
    if (op == VOP_FIRST_NONZERO) {
      if (x != 0) return x;
      continue;
    }
    acc = binary_lane_bits(v->kind, acc, x, op);
  }
  return any ? acc : identity_bits(v->kind, op);
}

static uint64_t reduce_mask_bits(jc_vvector *v, jc_vmask *m) {
  if (m == NULL) return mask_full_bits(v->lanes);
  return m->bits;
}

int32_t jc_vector_reduce_int(int64_t vp, int64_t opp, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  int op = as_op(opp)->code;
  int64_t r = reduce_bits(v, op, reduce_mask_bits(v, (jc_vmask *)(intptr_t)maskp));
  int32_t out = (int32_t)r;
  if (v->kind == VK_BYTE) return (int32_t)(int8_t)out;
  if (v->kind == VK_SHORT) return (int32_t)(int16_t)out;
  return out;
}
int64_t jc_vector_reduce_long(int64_t vp, int64_t opp, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  int op = as_op(opp)->code;
  return reduce_bits(v, op, reduce_mask_bits(v, (jc_vmask *)(intptr_t)maskp));
}
int64_t jc_vector_reduce_fp(int64_t vp, int64_t opp, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  int op = as_op(opp)->code;
  int64_t r = reduce_bits(v, op, reduce_mask_bits(v, (jc_vmask *)(intptr_t)maskp));
  if (v->kind == VK_FLOAT) return f_bits(bits_f(r));
  return d_bits(bits_d(r));
}
int64_t jc_vector_reduce_to_long(int64_t vp, int64_t opp, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  int op = as_op(opp)->code;
  int64_t r = reduce_bits(v, op, reduce_mask_bits(v, (jc_vmask *)(intptr_t)maskp));
  if (v->kind == VK_FLOAT) {
    float f = bits_f(r);
    if (isnan(f)) return 0;
    if (f >= 9.223372036854776e18f) return INT64_MAX;
    if (f <= -9.223372036854776e18f) return INT64_MIN;
    return (int64_t)f;
  }
  if (v->kind == VK_DOUBLE) {
    double d = bits_d(r);
    if (isnan(d)) return 0;
    if (d >= 9.223372036854776e18) return INT64_MAX;
    if (d <= -9.223372036854776e18) return INT64_MIN;
    return (int64_t)d;
  }
  switch (v->kind) {
    case VK_BYTE: return (int64_t)(int8_t)r;
    case VK_SHORT: return (int64_t)(int16_t)r;
    case VK_INT: return (int64_t)(int32_t)r;
    default: return r;
  }
}

/* ------------------------------------------------------------ lanes/arrays */

int32_t jc_vector_lane_i32(int64_t vp, int32_t idx) {
  jc_vvector *v = as_vec(vp);
  if (idx < 0 || idx >= v->lanes) throw_ioobe("lane index");
  return (int32_t)vec_lane_bits(v, idx);
}
int64_t jc_vector_lane_i64(int64_t vp, int32_t idx) {
  jc_vvector *v = as_vec(vp);
  if (idx < 0 || idx >= v->lanes) throw_ioobe("lane index");
  return vec_lane_bits(v, idx);
}
int64_t jc_vector_with_lane32(int64_t vp, int32_t idx, int32_t val) {
  jc_vvector *v = as_vec(vp);
  if (idx < 0 || idx >= v->lanes) throw_ioobe("lane index");
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  memcpy(out->data, v->data, sizeof v->data);
  vec_set_lane_bits(out, idx, scalar_to_bits(v->kind, val, 0));
  return (int64_t)(intptr_t)out;
}
int64_t jc_vector_with_lane64(int64_t vp, int32_t idx, int64_t val) {
  jc_vvector *v = as_vec(vp);
  if (idx < 0 || idx >= v->lanes) throw_ioobe("lane index");
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  memcpy(out->data, v->data, sizeof v->data);
  int is_bits = (v->kind == VK_FLOAT || v->kind == VK_DOUBLE);
  vec_set_lane_bits(out, idx, scalar_to_bits(v->kind, val, is_bits));
  return (int64_t)(intptr_t)out;
}

static void *new_prim_array(const char *desc, int32_t len, int32_t elem) {
  return jc_newarray(jc_class_for_name(desc), len, elem);
}

static int64_t read_prim_array(const jc_array *a, int32_t idx) {
  const uint8_t *p = (const uint8_t *)a->data + (size_t)idx * (size_t)a->elem_size;
  switch (a->elem_size) {
    case 1: return (int64_t)*(const uint8_t *)p;
    case 2: { int16_t x; memcpy(&x, p, 2); return x; }
    case 4: { int32_t x; memcpy(&x, p, 4); return x; }
    case 8: { int64_t x; memcpy(&x, p, 8); return x; }
  }
  return 0;
}
static void write_prim_array(jc_array *a, int32_t idx, int64_t v) {
  uint8_t *p = (uint8_t *)a->data + (size_t)idx * (size_t)a->elem_size;
  switch (a->elem_size) {
    case 1: *(uint8_t *)p = (uint8_t)v; break;
    case 2: { uint16_t x = (uint16_t)v; memcpy(p, &x, 2); break; }
    case 4: { uint32_t x = (uint32_t)v; memcpy(p, &x, 4); break; }
    case 8: { uint64_t x = (uint64_t)v; memcpy(p, &x, 8); break; }
  }
}
static int64_t array_scalar_to_bits(int kind, int64_t raw) {
  switch (kind) {
    case VK_BYTE: return (int64_t)(int8_t)raw;
    case VK_SHORT: return (int64_t)(int16_t)raw;
    case VK_INT: return (int64_t)(int32_t)raw;
    case VK_LONG: return raw;
    case VK_FLOAT: return (int64_t)(uint32_t)raw;
    case VK_DOUBLE: return raw;
  }
  return raw;
}

int64_t jc_vector_from_array(int64_t species, int64_t arrp, int32_t off, int64_t maskp, jc_class *cls) {
  jc_vspecies *sp = as_species(species);
  if (arrp == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)arrp;
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  if (off < 0 || (int64_t)off + sp->lanes > arr->length) throw_ioobe("array range");
  jc_vvector *v = vec_alloc(cls ? cls : vector_class_for_kind(sp->kind), sp->kind, sp->lanes, sp->bits);
  for (int i = 0; i < sp->lanes; i++) {
    int64_t bits = 0;
    if (lane_active(m, i)) {
      int64_t raw = read_prim_array(arr, off + i);
      bits = array_scalar_to_bits(sp->kind, raw);
    }
    vec_set_lane_bits(v, i, bits);
  }
  return (int64_t)(intptr_t)v;
}

int64_t jc_vector_species_from_array(int64_t species, int64_t arrp, int32_t off) {
  jc_vspecies *sp = as_species(species);
  return jc_vector_from_array(species, arrp, off, 0, vector_class_for_kind(sp->kind));
}

void jc_vector_into_array(int64_t vp, int64_t arrp, int32_t off, int64_t maskp) {
  jc_vvector *v = as_vec(vp);
  if (arrp == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)arrp;
  jc_vmask *m = (jc_vmask *)(intptr_t)maskp;
  if (off < 0 || (int64_t)off + v->lanes > arr->length) throw_ioobe("array range");
  for (int i = 0; i < v->lanes; i++) {
    if (!lane_active(m, i)) continue;
    write_prim_array(arr, off + i, vec_lane_bits(v, i));
  }
}

static int64_t vector_to_array_kind(jc_vvector *v, int targetKind) {
  const char *desc = "[I";
  int32_t elem = kind_size(targetKind);
  switch (targetKind) {
    case VK_BYTE: desc = "[B"; break;
    case VK_SHORT: desc = "[S"; break;
    case VK_INT: desc = "[I"; break;
    case VK_LONG: desc = "[J"; break;
    case VK_FLOAT: desc = "[F"; break;
    case VK_DOUBLE: desc = "[D"; break;
  }
  jc_array *a = (jc_array *)new_prim_array(desc, v->lanes, elem);
  for (int i = 0; i < v->lanes; i++) {
    int64_t bits = vec_lane_bits(v, i);
    int64_t out = bits;
    if (targetKind == VK_FLOAT && v->kind == VK_DOUBLE) out = f_bits((float)bits_d(bits));
    else if (targetKind == VK_DOUBLE && v->kind == VK_FLOAT) out = d_bits((double)bits_f(bits));
    else if (targetKind == VK_INT || targetKind == VK_LONG || targetKind == VK_SHORT || targetKind == VK_BYTE) {
      double d = 0;
      int is_fp = 0;
      if (v->kind == VK_FLOAT) { d = bits_f(bits); is_fp = 1; }
      else if (v->kind == VK_DOUBLE) { d = bits_d(bits); is_fp = 1; }
      if (is_fp) {
        if (isnan(d)) out = 0;
        else if (targetKind == VK_LONG) {
          if (d >= 9.223372036854776e18) out = INT64_MAX;
          else if (d <= -9.223372036854776e18) out = INT64_MIN;
          else out = (int64_t)d;
        } else {
          if (d >= 2147483647.0) out = 2147483647LL;
          else if (d <= -2147483648.0) out = -2147483648LL;
          else out = (int32_t)d;
        }
      }
    }
    write_prim_array(a, i, out);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_vector_to_array(int64_t vp) {
  jc_vvector *v = as_vec(vp);
  return vector_to_array_kind(v, v->kind);
}
int64_t jc_vector_to_int_array(int64_t vp) { return vector_to_array_kind(as_vec(vp), VK_INT); }
int64_t jc_vector_to_long_array(int64_t vp) { return vector_to_array_kind(as_vec(vp), VK_LONG); }
int64_t jc_vector_to_double_array(int64_t vp) { return vector_to_array_kind(as_vec(vp), VK_DOUBLE); }

int64_t jc_vector_add_index(int64_t vp, int32_t offset) {
  jc_vvector *v = as_vec(vp);
  jc_vvector *out = vec_alloc(v->klass, v->kind, v->lanes, v->bits);
  for (int i = 0; i < v->lanes; i++) {
    int64_t a = vec_lane_bits(v, i);
    int64_t add = (int64_t)i * (int64_t)offset;
    int64_t r;
    if (v->kind == VK_FLOAT) r = f_bits((float)(bits_f(a) + (float)add));
    else if (v->kind == VK_DOUBLE) r = d_bits((double)(bits_d(a) + (double)add));
    else r = binary_lane_bits(v->kind, a, scalar_to_bits(v->kind, add, 0), VOP_ADD);
    vec_set_lane_bits(out, i, r);
  }
  return (int64_t)(intptr_t)out;
}

static int64_t reinterpret_as(int64_t vp, int targetKind) {
  jc_vvector *v = as_vec(vp);
  int32_t totalBytes = v->lanes * kind_size(v->kind);
  int32_t lanes = totalBytes / kind_size(targetKind);
  if (lanes < 1) lanes = 1;
  if (lanes > 64) lanes = 64;
  jc_vvector *out = vec_alloc(vector_class_for_kind(targetKind), targetKind, lanes, totalBytes * 8);
  memcpy(out->data, v->data, (size_t)totalBytes);
  return (int64_t)(intptr_t)out;
}
int64_t jc_vector_reinterpret_as_byte(int64_t v) { return reinterpret_as(v, VK_BYTE); }
int64_t jc_vector_reinterpret_as_short(int64_t v) { return reinterpret_as(v, VK_SHORT); }
int64_t jc_vector_reinterpret_as_int(int64_t v) { return reinterpret_as(v, VK_INT); }
int64_t jc_vector_reinterpret_as_long(int64_t v) { return reinterpret_as(v, VK_LONG); }
int64_t jc_vector_reinterpret_as_float(int64_t v) { return reinterpret_as(v, VK_FLOAT); }
int64_t jc_vector_reinterpret_as_double(int64_t v) { return reinterpret_as(v, VK_DOUBLE); }

int64_t jc_vector_view_as_integral(int64_t vp) {
  jc_vvector *v = as_vec(vp);
  switch (v->kind) {
    case VK_BYTE: case VK_SHORT: case VK_INT: case VK_LONG: return vp;
    case VK_FLOAT: return reinterpret_as(vp, VK_INT);
    case VK_DOUBLE: return reinterpret_as(vp, VK_LONG);
  }
  return vp;
}
int64_t jc_vector_view_as_floating(int64_t vp) {
  jc_vvector *v = as_vec(vp);
  switch (v->kind) {
    case VK_FLOAT: case VK_DOUBLE: return vp;
    case VK_INT: return reinterpret_as(vp, VK_FLOAT);
    case VK_LONG: return reinterpret_as(vp, VK_DOUBLE);
    default: return vp;
  }
}

int64_t jc_vector_to_string(int64_t vp) {
  jc_vvector *v = as_vec(vp);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int i = 0; i < v->lanes; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    int64_t b = vec_lane_bits(v, i);
    switch (v->kind) {
      case VK_BYTE:
      case VK_SHORT:
      case VK_INT: jc_sb_append_int(sb, (int32_t)b); break;
      case VK_LONG: jc_sb_append_long(sb, b); break;
      case VK_FLOAT: jc_sb_append_str(sb, jc_float_to_string(b)); break;
      case VK_DOUBLE: jc_sb_append_str(sb, jc_double_to_string(b)); break;
    }
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int32_t jc_vector_equals(int64_t ap, int64_t bp) {
  if (ap == bp) return 1;
  if (ap == 0 || bp == 0) return 0;
  jc_vvector *a = (jc_vvector *)(intptr_t)ap;
  jc_vvector *b = (jc_vvector *)(intptr_t)bp;
  if (a->kind != b->kind || a->lanes != b->lanes) return 0;
  for (int i = 0; i < a->lanes; i++) {
    if (vec_lane_bits(a, i) != vec_lane_bits(b, i)) return 0;
  }
  return 1;
}
int32_t jc_vector_hash_code(int64_t vp) {
  jc_vvector *v = as_vec(vp);
  int32_t h = v->kind * 31 + v->lanes;
  for (int i = 0; i < v->lanes; i++) {
    h = h * 31 + (int32_t)vec_lane_bits(v, i);
  }
  return h;
}

/* --------------------------------------------------------------- masks */

static jc_vmask *as_mask(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_vmask *)(intptr_t)o;
}

int64_t jc_mask_from_long(int64_t species, int64_t bits) {
  jc_vspecies *sp = as_species(species);
  return (int64_t)(intptr_t)mask_alloc(sp->kind, sp->lanes, (uint64_t)bits);
}

int64_t jc_mask_from_array(int64_t species, int64_t arrp, int32_t off) {
  jc_vspecies *sp = as_species(species);
  if (arrp == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arrp;
  if (off < 0 || (int64_t)off + sp->lanes > a->length) throw_ioobe("mask array range");
  uint64_t bits = 0;
  const uint8_t *data = (const uint8_t *)a->data;
  for (int i = 0; i < sp->lanes; i++) {
    if (data[(size_t)(off + i) * (size_t)a->elem_size] != 0) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(sp->kind, sp->lanes, bits);
}

int64_t jc_mask_from_values(int64_t species, int64_t arrp) {
  return jc_mask_from_array(species, arrp, 0);
}

int64_t jc_vector_species_load_mask(int64_t species, int64_t arrp, int32_t off) {
  return jc_mask_from_array(species, arrp, off);
}

int32_t jc_mask_length(int64_t mp) { return as_mask(mp)->lanes; }
int64_t jc_mask_species(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  int32_t bits = m->lanes * kind_bits(m->kind);
  return (int64_t)(intptr_t)species_make(m->kind, bits);
}
int64_t jc_mask_cast(int64_t mp, int64_t species) {
  jc_vmask *m = as_mask(mp);
  jc_vspecies *sp = as_species(species);
  (void)m;
  return (int64_t)(intptr_t)mask_alloc(sp->kind, sp->lanes, m->bits);
}
int64_t jc_mask_to_long(int64_t mp) { return (int64_t)as_mask(mp)->bits; }
int64_t jc_mask_to_array(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  jc_array *a = (jc_array *)new_prim_array("[Z", m->lanes, 1);
  uint8_t *data = (uint8_t *)a->data;
  for (int i = 0; i < m->lanes; i++) data[i] = (uint8_t)((m->bits >> i) & 1ULL);
  return (int64_t)(intptr_t)a;
}
void jc_mask_into_array(int64_t mp, int64_t arrp, int32_t off) {
  jc_vmask *m = as_mask(mp);
  if (arrp == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arrp;
  if (off < 0 || (int64_t)off + m->lanes > a->length) throw_ioobe("mask array range");
  uint8_t *data = (uint8_t *)a->data;
  for (int i = 0; i < m->lanes; i++) data[(size_t)(off + i) * (size_t)a->elem_size] = (uint8_t)((m->bits >> i) & 1ULL);
}
int32_t jc_mask_any_true(int64_t mp) { return as_mask(mp)->bits != 0; }
int32_t jc_mask_all_true(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  uint64_t full = mask_full_bits(m->lanes);
  return (m->bits & full) == full;
}
int32_t jc_mask_true_count(int64_t mp) { return __builtin_popcountll(as_mask(mp)->bits); }
int32_t jc_mask_first_true(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  if (m->bits == 0) return -1;
  return __builtin_ctzll(m->bits);
}
int32_t jc_mask_last_true(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  if (m->bits == 0) return -1;
  return 63 - __builtin_clzll(m->bits);
}

int64_t jc_mask_binary(int64_t ap, int64_t bp, int32_t op) {
  jc_vmask *a = as_mask(ap);
  jc_vmask *b = as_mask(bp);
  uint64_t bits = 0;
  switch (op) {
    case 1: bits = a->bits & b->bits; break;
    case 2: bits = a->bits | b->bits; break;
    case 3: bits = a->bits ^ b->bits; break;
    case 4: bits = a->bits & ~b->bits; break;
    case 5: bits = ~(a->bits ^ b->bits); break;
  }
  return (int64_t)(intptr_t)mask_alloc(a->kind, a->lanes, bits);
}
int64_t jc_mask_not(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  return (int64_t)(intptr_t)mask_alloc(m->kind, m->lanes, ~m->bits);
}
int64_t jc_mask_index_in_range_i(int64_t mp, int32_t from, int32_t to) {
  jc_vmask *m = as_mask(mp);
  uint64_t bits = 0;
  for (int i = 0; i < m->lanes; i++) {
    if (!((m->bits >> i) & 1ULL)) continue;
    int64_t idx = (int64_t)from + i;
    if (idx >= 0 && idx < to) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(m->kind, m->lanes, bits);
}
int64_t jc_mask_index_in_range_l(int64_t mp, int64_t from, int64_t to) {
  jc_vmask *m = as_mask(mp);
  uint64_t bits = 0;
  for (int i = 0; i < m->lanes; i++) {
    if (!((m->bits >> i) & 1ULL)) continue;
    int64_t idx = from + i;
    if (idx >= 0 && idx < to) bits |= (1ULL << i);
  }
  return (int64_t)(intptr_t)mask_alloc(m->kind, m->lanes, bits);
}
int64_t jc_mask_to_vector(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  jc_vvector *v = vec_alloc(vector_class_for_kind(m->kind), m->kind, m->lanes, m->lanes * kind_bits(m->kind));
  for (int i = 0; i < m->lanes; i++) {
    int32_t on = (int32_t)((m->bits >> i) & 1ULL);
    int64_t bits = 0;
    if (on) {
      switch (m->kind) {
        case VK_FLOAT: bits = f_bits(-1.0f); break;
        case VK_DOUBLE: bits = d_bits(-1.0); break;
        default: bits = -1; break;
      }
    }
    vec_set_lane_bits(v, i, bits);
  }
  return (int64_t)(intptr_t)v;
}
int32_t jc_mask_lane_is_set(int64_t mp, int32_t idx) {
  jc_vmask *m = as_mask(mp);
  if (idx < 0 || idx >= m->lanes) return 0;
  return (int32_t)((m->bits >> idx) & 1ULL);
}
int64_t jc_mask_check(int64_t mp, int64_t arg) {
  (void)arg;
  return mp;
}
int64_t jc_mask_compress(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  uint64_t out = 0;
  int n = 0;
  for (int i = 0; i < m->lanes; i++) {
    if ((m->bits >> i) & 1ULL) out |= (1ULL << n++);
  }
  return (int64_t)(intptr_t)mask_alloc(m->kind, m->lanes, out);
}
int64_t jc_mask_to_string(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("Mask[", 5));
  for (int i = 0; i < m->lanes; i++) {
    jc_sb_append_char(sb, ((m->bits >> i) & 1ULL) ? 'T' : '.');
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
int32_t jc_mask_equals(int64_t ap, int64_t bp) {
  if (ap == bp) return 1;
  if (ap == 0 || bp == 0) return 0;
  jc_vmask *a = (jc_vmask *)(intptr_t)ap;
  jc_vmask *b = (jc_vmask *)(intptr_t)bp;
  return a->kind == b->kind && a->lanes == b->lanes && a->bits == b->bits;
}
int32_t jc_mask_hash_code(int64_t mp) {
  jc_vmask *m = as_mask(mp);
  uint64_t x = m->bits ^ ((uint64_t)m->lanes << 32) ^ (uint64_t)m->kind;
  return (int32_t)(x ^ (x >> 32));
}
