/* java.lang.invoke: MethodType, MethodHandles.Lookup, MethodHandle adapters,
 * Constant/Identity/zero handles and CallSite. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

#define MH_MAX_PARAMS 16
#define MH_MODE_PUBLIC 0x01
#define MH_MODE_PRIVATE 0x02
#define MH_MODE_PROTECTED 0x04
#define MH_MODE_PACKAGE 0x08
#define MH_MODE_MODULE 0x10
#define MH_MODE_UNCONDITIONAL 0x20
#define MH_MODE_ORIGINAL 0x40
#define MH_MODE_FULL 0x5F
#define MH_MODE_PUBLIC_LOOKUP 0x20

static void mh_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void mh_wrong_type(const char *msg) {
  mh_throw("java/lang/invoke/WrongMethodTypeException", msg);
}

static void mh_illegal_arg(const char *msg) {
  mh_throw("java/lang/IllegalArgumentException", msg);
}

static char *mh_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  if (out == NULL) return NULL;
  memcpy(out, s, n + 1);
  return out;
}

static char *mh_to_utf8(int64_t s) {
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

/* ------------------------------------------------------------ descriptors */

typedef struct {
  char *ret;
  char *params[MH_MAX_PARAMS];
  int32_t nparams;
} MhSig;

static int mh_type_len(const char *p) {
  const char *s = p;
  if (*s == '[') {
    while (*s == '[') s++;
    if (*s == 'L') {
      s++;
      while (*s && *s != ';') s++;
      if (*s == ';') s++;
    } else if (*s) {
      s++;
    }
    return (int)(s - p);
  }
  if (*s == 'L') {
    s++;
    while (*s && *s != ';') s++;
    if (*s == ';') s++;
    return (int)(s - p);
  }
  if (*s) return 1;
  return 0;
}

static char *mh_slice_dup(const char *p, int len) {
  char *out = (char *)GC_MALLOC((size_t)len + 1);
  memcpy(out, p, (size_t)len);
  out[len] = '\0';
  return out;
}

static int mh_parse_sig_desc(const char *desc, MhSig *sig) {
  memset(sig, 0, sizeof *sig);
  if (desc == NULL || desc[0] != '(') return 0;
  const char *p = desc + 1;
  while (*p && *p != ')') {
    int len = mh_type_len(p);
    if (len <= 0) return 0;
    if (sig->nparams >= MH_MAX_PARAMS) return 0;
    sig->params[sig->nparams++] = mh_slice_dup(p, len);
    p += len;
  }
  if (*p != ')') return 0;
  p++;
  int rlen = mh_type_len(p);
  if (rlen <= 0) return 0;
  sig->ret = mh_slice_dup(p, rlen);
  return 1;
}

static char *mh_build_desc(const MhSig *sig) {
  size_t len = 2 + strlen(sig->ret);
  for (int32_t i = 0; i < sig->nparams; i++) len += strlen(sig->params[i]);
  char *out = (char *)GC_MALLOC(len);
  size_t n = 0;
  out[n++] = '(';
  for (int32_t i = 0; i < sig->nparams; i++) {
    size_t l = strlen(sig->params[i]);
    memcpy(out + n, sig->params[i], l);
    n += l;
  }
  out[n++] = ')';
  size_t rl = strlen(sig->ret);
  memcpy(out + n, sig->ret, rl);
  n += rl;
  out[n] = '\0';
  return out;
}

static int mh_is_ref_desc(const char *t) { return t[0] == 'L' || t[0] == '['; }

static int mh_desc_equal(const char *a, const char *b) {
  return a != NULL && b != NULL && strcmp(a, b) == 0;
}

static char *mh_desc_of_class(jc_class *k) {
  if (k == NULL) return NULL;
  const char *n = k->name;
  if (n == NULL) return NULL;
  if (strcmp(n, "boolean") == 0) return mh_strdup("Z");
  if (strcmp(n, "byte") == 0) return mh_strdup("B");
  if (strcmp(n, "char") == 0) return mh_strdup("C");
  if (strcmp(n, "short") == 0) return mh_strdup("S");
  if (strcmp(n, "int") == 0) return mh_strdup("I");
  if (strcmp(n, "long") == 0) return mh_strdup("J");
  if (strcmp(n, "float") == 0) return mh_strdup("F");
  if (strcmp(n, "double") == 0) return mh_strdup("D");
  if (strcmp(n, "void") == 0) return mh_strdup("V");
  if (n[0] == '[') return mh_strdup(n);
  size_t len = strlen(n) + 3;
  char *out = (char *)GC_MALLOC(len);
  snprintf(out, len, "L%s;", n);
  return out;
}

static jc_class *mh_class_of_desc_slice(const char *p, int len) {
  if (len <= 0) return NULL;
  if (p[0] == 'L') {
    char buf[512];
    int n = len - 2;
    if (n < 0) n = 0;
    if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
    memcpy(buf, p + 1, (size_t)n);
    buf[n] = '\0';
    return jc_class_for_name(buf);
  }
  if (p[0] == '[') {
    char buf[512];
    int n = len;
    if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
    memcpy(buf, p, (size_t)n);
    buf[n] = '\0';
    return jc_class_for_name(buf);
  }
  switch (p[0]) {
    case 'Z': return jc_class_for_name("boolean");
    case 'B': return jc_class_for_name("byte");
    case 'C': return jc_class_for_name("char");
    case 'S': return jc_class_for_name("short");
    case 'I': return jc_class_for_name("int");
    case 'J': return jc_class_for_name("long");
    case 'F': return jc_class_for_name("float");
    case 'D': return jc_class_for_name("double");
    case 'V': return jc_class_for_name("void");
  }
  return NULL;
}

static jc_class *mh_class_of_desc(const char *t) {
  if (t == NULL) return NULL;
  return mh_class_of_desc_slice(t, (int)strlen(t));
}

/* --------------------------------------------------------- primitive conv */

static double mh_bits_to_double(int64_t v) {
  double d;
  uint64_t u = (uint64_t)v;
  memcpy(&d, &u, 8);
  return d;
}

static int64_t mh_double_to_bits(double d) {
  uint64_t u;
  memcpy(&u, &d, 8);
  return (int64_t)u;
}

static float mh_bits_to_float(int64_t v) {
  float f;
  uint32_t u = (uint32_t)v;
  memcpy(&f, &u, 4);
  return f;
}

static int64_t mh_float_to_bits(float f) {
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

static int64_t mh_norm_prim(char k, int64_t v) {
  switch (k) {
    case 'Z': return v != 0 ? 1 : 0;
    case 'B': return (int64_t)(int8_t)v;
    case 'S': return (int64_t)(int16_t)v;
    case 'C': return (int64_t)(uint16_t)v;
    case 'I': return (int64_t)(int32_t)v;
    case 'J': return v;
    case 'F': return (int64_t)(uint32_t)v;
    case 'D': return v;
  }
  return v;
}

static int mh_is_int_kind(char k) {
  return k == 'Z' || k == 'B' || k == 'S' || k == 'C' || k == 'I';
}

static int64_t mh_convert_prim(char from, char to, int64_t v) {
  if (from == to) return mh_norm_prim(to, v);
  if (from == 'V' || to == 'V') mh_wrong_type("cannot convert void");
  if (from == 'Z' || to == 'Z') {
    if (to == 'Z') return v != 0 ? 1 : 0;
    return mh_convert_prim('I', to, v != 0 ? 1 : 0);
  }
  if (from == 'F') {
    float f = mh_bits_to_float(v);
    if (to == 'D') return mh_double_to_bits((double)f);
    if (to == 'I') return mh_norm_prim('I', jc_f2i(v));
    if (to == 'J') return jc_f2l(v);
    if (to == 'B' || to == 'S' || to == 'C') return mh_norm_prim(to, jc_f2i(v));
  }
  if (from == 'D') {
    double d = mh_bits_to_double(v);
    if (to == 'F') return mh_float_to_bits((float)d);
    if (to == 'I') return mh_norm_prim('I', jc_d2i(v));
    if (to == 'J') return jc_d2l(v);
    if (to == 'B' || to == 'S' || to == 'C') return mh_norm_prim(to, jc_d2i(v));
  }
  if (from == 'J') {
    if (to == 'F') return mh_float_to_bits((float)v);
    if (to == 'D') return mh_double_to_bits((double)v);
    if (mh_is_int_kind(to)) return mh_norm_prim(to, v);
  }
  if (mh_is_int_kind(from)) {
    int64_t iv = mh_norm_prim(from, v);
    if (to == 'J') return iv;
    if (to == 'F') return mh_float_to_bits((float)iv);
    if (to == 'D') return mh_double_to_bits((double)iv);
    if (mh_is_int_kind(to)) return mh_norm_prim(to, iv);
  }
  mh_wrong_type("unsupported primitive conversion");
  return 0;
}

static char mh_wrapper_kind(jc_class *k) {
  if (k == NULL || k->name == NULL) return 0;
  const char *n = k->name;
  if (strcmp(n, "java/lang/Boolean") == 0) return 'Z';
  if (strcmp(n, "java/lang/Byte") == 0) return 'B';
  if (strcmp(n, "java/lang/Character") == 0) return 'C';
  if (strcmp(n, "java/lang/Short") == 0) return 'S';
  if (strcmp(n, "java/lang/Integer") == 0) return 'I';
  if (strcmp(n, "java/lang/Long") == 0) return 'J';
  if (strcmp(n, "java/lang/Float") == 0) return 'F';
  if (strcmp(n, "java/lang/Double") == 0) return 'D';
  return 0;
}

static jc_class *mh_box_class(char k) {
  switch (k) {
    case 'Z': return jc_class_for_name("java/lang/Boolean");
    case 'B': return jc_class_for_name("java/lang/Byte");
    case 'C': return jc_class_for_name("java/lang/Character");
    case 'S': return jc_class_for_name("java/lang/Short");
    case 'I': return jc_class_for_name("java/lang/Integer");
    case 'J': return jc_class_for_name("java/lang/Long");
    case 'F': return jc_class_for_name("java/lang/Float");
    case 'D': return jc_class_for_name("java/lang/Double");
  }
  return NULL;
}

static int64_t mh_box_raw(char k, int64_t raw) {
  jc_class *bk = mh_box_class(k);
  if (bk == NULL) return raw;
  return jc_box(bk, mh_norm_prim(k, raw));
}

static int64_t mh_unbox_to(int64_t obj, const char *to_type) {
  if (obj == 0) jc_throw_null();
  char target = to_type[0];
  if (mh_is_ref_desc(to_type)) return obj;
  jc_class *ok = jc_class_of(obj);
  char from = mh_wrapper_kind(ok);
  if (from == 0) {
    const char *nm = ok != NULL && ok->name != NULL ? ok->name : "?";
    mh_throw("java/lang/ClassCastException", nm);
  }
  int64_t raw = jc_unbox(obj);
  return mh_convert_prim(from, target, raw);
}

int64_t jc_mh_unbox_to_desc(int64_t obj, int64_t desc) {
  if (desc == 0) jc_throw_null();
  char *d = mh_to_utf8(desc);
  if (d == NULL || d[0] == '\0') mh_illegal_arg("bad conversion descriptor");
  return mh_unbox_to(obj, d);
}

static int mh_prim_widens(char from, char to);

static int mh_class_assignable_from(jc_class *from, jc_class *to) {
  if (to == NULL) return 0;
  if (to->name != NULL && strcmp(to->name, "java/lang/Object") == 0) return 1;
  if (from == NULL) return 0;
  for (jc_class *c = from; c != NULL; c = c->super) {
    if (c == to) return 1;
    if (c->name != NULL && to->name != NULL && strcmp(c->name, to->name) == 0)
      return 1;
  }
  if (from->interfaces_count > 0) {
    for (int32_t i = 0; i < from->interfaces_count; i++) {
      jc_class *in = (jc_class *)from->interfaces[i];
      if (in != NULL && mh_class_assignable_from(in, to)) return 1;
    }
  }
  return 0;
}

static int mh_is_void_desc(const char *t) { return t != NULL && t[0] == 'V' && t[1] == 0; }

static int mh_can_convert_desc(const char *src, const char *dst, int explicit) {
  if (src == NULL || dst == NULL) return 0;
  if (mh_desc_equal(src, dst)) return 1;
  if (explicit) return 1;
  if (mh_is_void_desc(src) || mh_is_void_desc(dst)) return 1;
  int sr = mh_is_ref_desc(src), dr = mh_is_ref_desc(dst);
  if (!sr && !dr) return mh_prim_widens(src[0], dst[0]);
  if (strcmp(src, "Ljava/lang/Object;") == 0 || strcmp(dst, "Ljava/lang/Object;") == 0)
    return 1;
  if (!sr && dr) {
    jc_class *bk = mh_box_class(src[0]);
    jc_class *dk = mh_class_of_desc(dst);
    return bk != NULL && mh_class_assignable_from(bk, dk);
  }
  if (sr && !dr) {
    if (dst[0] == 'V') return 1;
    jc_class *sk = mh_class_of_desc(src);
    jc_class *dw = mh_box_class(dst[0]);
    if (sk == NULL || dw == NULL) return 0;
    char fk = mh_wrapper_kind(sk);
    if (fk != 0) return mh_prim_widens(fk, dst[0]);
    return mh_class_assignable_from(dw, sk);
  }
  return 1;
}

static int64_t mh_convert_type_mode(const char *from_type, const char *to_type,
                                    int64_t val, int explicit);

static int64_t mh_convert_type(const char *from_type, const char *to_type, int64_t val) {
  return mh_convert_type_mode(from_type, to_type, val, 0);
}


static int mh_prim_widens(char from, char to) {
  if (from == to) return 1;
  switch (from) {
    case 'B': return to == 'S' || to == 'I' || to == 'J' || to == 'F' || to == 'D';
    case 'S': return to == 'I' || to == 'J' || to == 'F' || to == 'D';
    case 'C': return to == 'I' || to == 'J' || to == 'F' || to == 'D';
    case 'I': return to == 'J' || to == 'F' || to == 'D';
    case 'J': return to == 'F' || to == 'D';
    case 'F': return to == 'D';
    default: return 0;
  }
}

static int64_t mh_convert_type_mode(const char *from_type, const char *to_type,
                                    int64_t val, int explicit) {
  if (from_type == NULL || to_type == NULL)
    mh_wrong_type("missing conversion type");
  if (mh_desc_equal(from_type, to_type)) return val;
  if (mh_is_void_desc(from_type) || mh_is_void_desc(to_type)) return 0;
  int from_ref = mh_is_ref_desc(from_type);
  int to_ref = mh_is_ref_desc(to_type);
  if (from_ref && to_ref) {
    if (strcmp(to_type, "Ljava/lang/Object;") == 0 || val == 0) return val;
    jc_class *k = mh_class_of_desc(to_type);
    if (k != NULL) return jc_checkcast(val, k);
    return val;
  }
  if (!from_ref && !to_ref) {
    if (!explicit && !mh_prim_widens(from_type[0], to_type[0]))
      mh_wrong_type("cannot narrow primitive conversion");
    return mh_convert_prim(from_type[0], to_type[0], val);
  }
  if (from_ref && !to_ref) {
    if (val == 0) {
      if (explicit) return 0;
      jc_throw_null();
    }
    if (explicit) return mh_unbox_to(val, to_type);
    jc_class *ok = jc_class_of(val);
    char from = mh_wrapper_kind(ok);
    if (from == 0) {
      const char *nm = ok != NULL && ok->name != NULL ? ok->name : "?";
      mh_throw("java/lang/ClassCastException", nm);
    }
    if (!mh_prim_widens(from, to_type[0]))
      mh_wrong_type("cannot narrow unboxed value");
    return mh_convert_prim(from, to_type[0], jc_unbox(val));
  }
  /* primitive -> reference: box then optionally cast */
  int64_t boxed = mh_box_raw(from_type[0], val);
  if (strcmp(to_type, "Ljava/lang/Object;") == 0) return boxed;
  jc_class *tk = mh_class_of_desc(to_type);
  if (tk == NULL) return boxed;
  jc_class *bk = mh_box_class(from_type[0]);
  if (tk == bk) return boxed;
  return jc_checkcast(boxed, tk);
}

int64_t jc_mh_varhandle_convert_value(const char *from_type, const char *to_type,
                                      int64_t val) {
  if (from_type == NULL || to_type == NULL)
    mh_wrong_type("missing VarHandle conversion type");
  if (strcmp(from_type, to_type) == 0) {
    if (!mh_is_ref_desc(from_type)) return mh_norm_prim(to_type[0], val);
    return val;
  }
  int from_ref = mh_is_ref_desc(from_type);
  int to_ref = mh_is_ref_desc(to_type);
  if (!from_ref && !to_ref) {
    if (!mh_prim_widens(from_type[0], to_type[0]))
      mh_wrong_type("incompatible VarHandle value type");
    return mh_convert_prim(from_type[0], to_type[0], val);
  }
  if (from_ref && !to_ref) {
    if (val == 0) jc_throw_null();
    jc_class *ok = jc_class_of(val);
    char fk = mh_wrapper_kind(ok);
    if (fk == 0) {
      const char *nm = ok != NULL && ok->name != NULL ? ok->name : "?";
      mh_throw("java/lang/ClassCastException", nm);
    }
    if (!mh_prim_widens(fk, to_type[0]))
      mh_wrong_type("incompatible VarHandle value type");
    int64_t raw = jc_unbox(val);
    return mh_convert_prim(fk, to_type[0], raw);
  }
  if (!from_ref && to_ref) {
    int64_t boxed = mh_box_raw(from_type[0], val);
    if (strcmp(to_type, "Ljava/lang/Object;") == 0) return boxed;
    jc_class *tk = mh_class_of_desc(to_type);
    if (tk == NULL) return boxed;
    jc_class *bk = mh_box_class(from_type[0]);
    if (tk == bk) return boxed;
    return jc_checkcast(boxed, tk);
  }
  if (val == 0) return 0;
  if (strcmp(to_type, "Ljava/lang/Object;") == 0) return val;
  jc_class *tk = mh_class_of_desc(to_type);
  if (tk != NULL) return jc_checkcast(val, tk);
  return val;
}

int64_t jc_mh_varhandle_convert_return(const char *from_type, const char *to_type,
                                       int64_t val) {
  return jc_mh_varhandle_convert_value(from_type, to_type, val);
}

int64_t jc_mh_convert_value(const char *from_desc, const char *to_desc,
                            int64_t val, int32_t explicit) {
  return mh_convert_type_mode(from_desc, to_desc, val, explicit);
}

/* --------------------------------------------------------------- objects */

typedef struct {
  jc_class *cls;
  jc_class *prev;
  int32_t modes;
} MhLookup;

typedef struct {
  int32_t kind; /* 0 const, 1 mutable, 2 volatile */
  int64_t target;
  char *type_desc;
} MhCallSite;

typedef struct MhLambdaSite {
  jc_class *iface;
  jc_class *cls;
  char *name;
  char *sam_desc;
  char *call_desc;
  char *call_ret;
  char *sam_ret;
  int32_t cap_count;
  int32_t sam_count;
  int64_t impl;
} MhLambdaSite;

typedef struct {
  int32_t nclauses;
  int32_t nvars;
  int32_t nargs;
  int64_t *init;
  int64_t *step;
  int64_t *pred;
  int64_t *fini;
  int32_t *var_index; /* -1 for void clause */
} MhLoop;

typedef struct {
  int32_t kind;     /* 0 normal, 1 filter/collect, 2 insert, 3 permute, 4 drop, 5 filterValue */
  int32_t pos;
  int32_t count;
  int64_t target;
  int64_t target2;
  int64_t *bound;
  int64_t *modes;   /* generic slots */
  int32_t *indices;
  char **coord_descs;
  int32_t ncoord;
  jc_class **coord_classes;
} MhVHAdapter;

typedef struct {
  int32_t ref_kind;
  jc_class *declaring;
  char *name;
  char *mdesc;      /* nominal method/field descriptor */
  int32_t access;
  int32_t is_field;
  int32_t field_static;
  int32_t field_set;
  int32_t ctor;
} MhInfo;

typedef struct {
  int32_t op;
  MhSig sig;
  int32_t pos;
  int32_t aux;       /* count/leading/length */
  int32_t aux2;      /* flags */
  int64_t target;
  int64_t target2;
  int64_t target3;
  int64_t *inserted;
  int64_t *filters;
  int32_t nfilters;
  int64_t *handles;
  int32_t nhandles;
  int64_t *inserted_coords;
  int32_t ninserted_coords;
  int32_t *reorder;
  int32_t nreorder;
  MhLoop *loop;
  MhVHAdapter *vh_adapter;
  MhInfo *info;
  int64_t value;
  jc_class *owner;
  jc_class *decl;
  char *name;
  char *mdesc;
  char *array_desc;
  char *elem_desc;
  void *fn;
  int32_t access;
  int32_t field_offset;
  int64_t field_addr;
  int32_t field_static;
  int64_t callsite;
  char *invoker_desc;
  int32_t ref_kind;
  int32_t explicit_cast;
  MhLambdaSite *lambda_site;
} MhState;

enum {
  MH_OP_STATIC = 1,
  MH_OP_VIRTUAL,
  MH_OP_SPECIAL,
  MH_OP_INTERFACE,
  MH_OP_CTOR,
  MH_OP_FIELD_GET,
  MH_OP_FIELD_SET,
  MH_OP_STATIC_FIELD_GET,
  MH_OP_STATIC_FIELD_SET,
  MH_OP_ARRAY_GET,
  MH_OP_ARRAY_SET,
  MH_OP_CONSTANT,
  MH_OP_IDENTITY,
  MH_OP_ZERO,
  MH_OP_INSERT,
  MH_OP_FILTER,
  MH_OP_GUARD,
  MH_OP_FOLD,
  MH_OP_COLLECT,
  MH_OP_SPREAD,
  MH_OP_COLLECT_ARRAY,
  MH_OP_VARARGS,
  MH_OP_ASTYPE,
  MH_OP_CALLSITE,
  MH_OP_INVOKER,
  MH_OP_SPREAD_INVOKER,
  MH_OP_FILTER_RETURN,
  MH_OP_DROP,
  MH_OP_ZERO_ARGS,
  MH_OP_ARRAY_LENGTH,
  MH_OP_ARRAY_NEW,
  MH_OP_BUILTIN_VIRTUAL,
  MH_OP_BUILTIN_STATIC,
  MH_OP_VARHANDLE,
  MH_OP_PERMUTE,
  MH_OP_CATCH,
  MH_OP_THROW,
  MH_OP_DROP_RETURN,
  MH_OP_TABLE_SWITCH,
  MH_OP_LOOP,
  MH_OP_COUNTED_LOOP,
  MH_OP_ITERATED_LOOP,
  MH_OP_TRY_FINALLY,
  MH_OP_VARHANDLE_INVOKER,
  MH_OP_INFO,
  MH_OP_FOREIGN_DOWN,
  MH_OP_DYNALINK,
  MH_OP_LAMBDA_FACTORY
};

static int64_t mh_alloc_object(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  memset((char *)o + 8, 0, (size_t)(k->size > 8 ? k->size - 8 : 8));
  return (int64_t)(intptr_t)o;
}

static int64_t mh_new_handle(const MhSig *sig) {
  int64_t obj = mh_alloc_object("java/lang/invoke/MethodHandle");
  MhState *st = (MhState *)GC_MALLOC(sizeof(MhState));
  memset(st, 0, sizeof *st);
  st->sig = *sig;
  *(MhState **)((char *)(intptr_t)obj + 8) = st;
  return obj;
}

static MhState *mh_handle_state(int64_t obj) {
  if (obj == 0) jc_throw_null();
  MhState *st = *(MhState **)((char *)(intptr_t)obj + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static int64_t mh_make_type_obj(const char *desc) {
  MhSig sig;
  if (desc == NULL || !mh_parse_sig_desc(desc, &sig))
    mh_wrong_type("bad MethodType descriptor");
  for (int i = 0; i < sig.nparams; i++) {
    if (mh_desc_equal(sig.params[i], "V"))
      mh_illegal_arg("parameter type cannot be void");
  }
  int64_t obj = mh_alloc_object("java/lang/invoke/MethodType");
  *(char **)((char *)(intptr_t)obj + 8) = mh_strdup(desc);
  return obj;
}

static const char *mh_type_obj_desc(int64_t obj) {
  if (obj == 0) jc_throw_null();
  const char *d = *(const char **)((char *)(intptr_t)obj + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static int64_t mh_make_handle_desc(const char *desc) {
  MhSig sig;
  if (!mh_parse_sig_desc(desc, &sig)) mh_wrong_type("bad method type descriptor");
  return mh_new_handle(&sig);
}

static char *mh_sig_desc_of(const MhSig *sig) {
  return mh_build_desc(sig);
}

static int64_t mh_handle_type_obj(int64_t mh) {
  MhState *st = mh_handle_state(mh);
  char *desc = mh_sig_desc_of(&st->sig);
  return mh_make_type_obj(desc);
}

/* ---------------------------------------------------------- Lookup access */

static MhLookup *mh_lookup_state(int64_t obj) {
  if (obj == 0) jc_throw_null();
  MhLookup *lk = *(MhLookup **)((char *)(intptr_t)obj + 8);
  if (lk == NULL) jc_throw_null();
  return lk;
}

static int64_t mh_new_lookup_obj(jc_class *cls, jc_class *prev, int32_t modes) {
  int64_t obj = mh_alloc_object("java/lang/invoke/MethodHandles$Lookup");
  MhLookup *lk = (MhLookup *)GC_MALLOC(sizeof(MhLookup));
  lk->cls = cls;
  lk->prev = prev;
  lk->modes = modes;
  *(MhLookup **)((char *)(intptr_t)obj + 8) = lk;
  return obj;
}

int64_t jc_mh_lookup_for_class(jc_class *cls) {
  if (cls == NULL) jc_throw_null();
  return mh_new_lookup_obj(cls, NULL, MH_MODE_FULL);
}

static int mh_lookup_class_allowed(MhLookup *lk, jc_class *k) {
  if (lk == NULL || k == NULL) return 0;
  if (lk->modes == 0) return 0;
  if (k->kind == JC_KIND_ARRAY || k->kind == JC_KIND_PRIMITIVE) return 1;
  if (k->access_flags & 0x0001) return 1; /* public */
  if (k == lk->cls) {
    return (lk->modes & (MH_MODE_PRIVATE | MH_MODE_PACKAGE)) != 0;
  }
  if (jc_reflect_same_nest(k, lk->cls))
    return (lk->modes & MH_MODE_PRIVATE) != 0;
  if (jc_reflect_same_package(k, lk->cls))
    return (lk->modes & MH_MODE_PACKAGE) != 0 && jc_reflect_class_accessible(k, lk->cls);
  return 0;
}

static int mh_lookup_member_allowed(MhLookup *lk, jc_class *decl, int32_t access,
                                    jc_class *receiver) {
  if (lk == NULL || decl == NULL) return 0;
  if (lk->modes == 0) return 0;
  if (!mh_lookup_class_allowed(lk, decl)) return 0;
  uint16_t flags = (uint16_t)access;
  if (flags & 0x0001) return 1;
  if (flags & 0x0002) {
    return (lk->modes & MH_MODE_PRIVATE) != 0 &&
           jc_reflect_member_accessible_flags(decl, access, lk->cls, receiver);
  }
  if (flags & 0x0004) {
    if (!(lk->modes & (MH_MODE_PROTECTED | MH_MODE_PACKAGE))) return 0;
    return jc_reflect_member_accessible_flags(decl, access, lk->cls, receiver);
  }
  if (!(lk->modes & MH_MODE_PACKAGE)) return 0;
  return jc_reflect_member_accessible_flags(decl, access, lk->cls, receiver);
}

int32_t jc_mh_lookup_field_access(int64_t lookup, jc_class *decl, int32_t access,
                                   jc_class *receiver) {
  if (lookup == 0) return 1;
  if (decl == NULL) return 0;
  MhLookup *lk = mh_lookup_state(lookup);
  return mh_lookup_member_allowed(lk, decl, access, receiver);
}

static int mh_find_method(jc_class *start, const char *name, const char *desc,
                          int32_t supers, int32_t allow_ctor,
                          jc_reflect_method_info *out) {
  if (start == NULL || name == NULL || desc == NULL) return 0;
  if (jc_reflect_lookup_method(start, name, desc, supers, allow_ctor, out)) return 1;
  /* Search superinterfaces for inherited default/interface methods. */
  for (jc_class *c = start; c != NULL; c = supers ? c->super : NULL) {
    if (c->interfaces_count > 0) {
      for (int32_t i = 0; i < c->interfaces_count; i++) {
        jc_class *in = (jc_class *)c->interfaces[i];
        if (in != NULL && jc_reflect_lookup_method(in, name, desc, 1, allow_ctor, out)) return 1;
      }
    }
    if (!supers) break;
  }
  return 0;
}

static int mh_find_method_or_iface(jc_class *start, const char *name, const char *desc,
                                   int32_t supers, int32_t allow_ctor,
                                   jc_reflect_method_info *out, jc_class **iface_out) {
  if (mh_find_method(start, name, desc, supers, allow_ctor, out)) {
    if (iface_out) *iface_out = NULL;
    return 1;
  }
  if (start != NULL && (start->access_flags & 0x0200) != 0) {
    if (iface_out) *iface_out = start;
    return 1;
  }
  return 0;
}

/* ----------------------------------------------------------- handle ops */

typedef int64_t (*MhFn0)(void);
typedef int64_t (*MhFn1)(int64_t);
typedef int64_t (*MhFn2)(int64_t, int64_t);
typedef int64_t (*MhFn3)(int64_t, int64_t, int64_t);
typedef int64_t (*MhFn4)(int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn5)(int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn6)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn7)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn8)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn9)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn10)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn11)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn12)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn13)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn14)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn15)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
typedef int64_t (*MhFn16)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);

static int64_t mh_call_fn(void *fn, int64_t *a, int n) {
  if (fn == NULL) {
    mh_throw("java/lang/UnsupportedOperationException", "method body is not compiled");
    return 0;
  }
  switch (n) {
    case 0: return ((MhFn0)fn)();
    case 1: return ((MhFn1)fn)(a[0]);
    case 2: return ((MhFn2)fn)(a[0], a[1]);
    case 3: return ((MhFn3)fn)(a[0], a[1], a[2]);
    case 4: return ((MhFn4)fn)(a[0], a[1], a[2], a[3]);
    case 5: return ((MhFn5)fn)(a[0], a[1], a[2], a[3], a[4]);
    case 6: return ((MhFn6)fn)(a[0], a[1], a[2], a[3], a[4], a[5]);
    case 7: return ((MhFn7)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6]);
    case 8: return ((MhFn8)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    case 9: return ((MhFn9)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8]);
    case 10: return ((MhFn10)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9]);
    case 11: return ((MhFn11)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10]);
    case 12: return ((MhFn12)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11]);
    case 13: return ((MhFn13)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12]);
    case 14: return ((MhFn14)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12], a[13]);
    case 15: return ((MhFn15)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12], a[13], a[14]);
    case 16: return ((MhFn16)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12], a[13], a[14], a[15]);
  }
  mh_wrong_type("too many method handle arguments");
  return 0;
}

static int mh_array_kind_from_desc(const char *desc) {
  if (desc == NULL || desc[0] != '[') return JC_EL_REF;
  if (desc[1] == '[') return JC_EL_REF;
  switch (desc[1]) {
    case 'Z': return JC_EL_BOOLEAN;
    case 'B': return JC_EL_BYTE;
    case 'C': return JC_EL_CHAR;
    case 'S': return JC_EL_SHORT;
    case 'I': return JC_EL_INT;
    case 'J': return JC_EL_LONG;
    case 'F': return JC_EL_FLOAT;
    case 'D': return JC_EL_DOUBLE;
    default: return JC_EL_REF;
  }
}

static int mh_elem_size_from_desc(const char *desc) {
  switch (mh_array_kind_from_desc(desc)) {
    case JC_EL_BOOLEAN: case JC_EL_BYTE: return 1;
    case JC_EL_CHAR: case JC_EL_SHORT: return 2;
    case JC_EL_INT: case JC_EL_FLOAT: return 4;
    default: return 8;
  }
}

static char *mh_array_component_desc(const char *array_desc) {
  if (array_desc == NULL || array_desc[0] != '[') return NULL;
  return mh_strdup(array_desc + 1);
}

static void *mh_resolve_virtual_fn_opt(jc_class *owner, const char *name, const char *desc,
                                       int64_t receiver) {
  if (receiver == 0) jc_throw_null();
  jc_class *rk = jc_class_of(receiver);
  if (owner != NULL && !jc_instanceof(receiver, owner)) {
    mh_throw("java/lang/ClassCastException", owner->name ? owner->name : "receiver");
  }
  for (jc_class *c = rk; c != NULL; c = c->super) {
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(c, name, desc, 0, 0, &info)) {
      if (c != rk && (info.access & 0x0002)) continue;
      if ((info.access & 0x0008) != 0) continue;
      if (info.fn != NULL) return info.fn;
    }
  }
  if (owner != NULL && (owner->access_flags & 0x0200) != 0) {
    void *fn = jc_itab_lookup_opt(rk, owner, name, desc);
    if (fn != NULL) return fn;
  }
  for (jc_class *c = rk; c != NULL; c = c->super) {
    for (int32_t i = 0; i < c->interfaces_count; i++) {
      jc_class *iface = (jc_class *)c->interfaces[i];
      if (iface == NULL) continue;
      void *fn = jc_itab_lookup_opt(rk, iface, name, desc);
      if (fn != NULL) return fn;
    }
  }
  return NULL;
}

static void *mh_resolve_virtual_fn(jc_class *owner, const char *name, const char *desc,
                                   int64_t receiver) {
  void *fn = mh_resolve_virtual_fn_opt(owner, name, desc, receiver);
  if (fn == NULL) mh_throw("java/lang/AbstractMethodError", name);
  return fn;
}

/* Builtin JDK classes have no compiled reflection metadata; support the most
 * common class methods through the runtime helpers. */
static int mh_builtin_static_call(jc_class *owner, const char *name, const char *desc,
                                  int64_t *args, int64_t *out) {
  const char *cn = owner != NULL && owner->name != NULL ? owner->name : "";
  if (strcmp(cn, "java/lang/String") == 0 && strcmp(name, "valueOf") == 0) {
    if (strcmp(desc, "(Ljava/lang/Object;)Ljava/lang/String;") == 0) {
      *out = jc_obj_toString(args[0]);
      return 1;
    }
    if (strcmp(desc, "(I)Ljava/lang/String;") == 0) {
      *out = jc_int_to_string((int32_t)args[0]);
      return 1;
    }
    if (strcmp(desc, "(J)Ljava/lang/String;") == 0) {
      *out = jc_long_to_string(args[0]);
      return 1;
    }
    if (strcmp(desc, "(Z)Ljava/lang/String;") == 0) {
      *out = jc_bool_to_string((int32_t)args[0]);
      return 1;
    }
    if (strcmp(desc, "(C)Ljava/lang/String;") == 0) {
      *out = jc_char_to_string((int32_t)args[0]);
      return 1;
    }
    if (strcmp(desc, "(F)Ljava/lang/String;") == 0) {
      *out = jc_float_to_string(args[0]);
      return 1;
    }
    if (strcmp(desc, "(D)Ljava/lang/String;") == 0) {
      *out = jc_double_to_string(args[0]);
      return 1;
    }
    if (strcmp(desc, "([C)Ljava/lang/String;") == 0) {
      *out = jc_string_from_chars(args[0]);
      return 1;
    }
  }
  if (strcmp(cn, "java/lang/Boolean") == 0 && strcmp(name, "parseBoolean") == 0 &&
      strcmp(desc, "(Ljava/lang/String;)Z") == 0) {
    *out = jc_boolean_parse(args[0]);
    return 1;
  }
  if (strcmp(cn, "java/lang/Integer") == 0) {
    if (strcmp(name, "parseInt") == 0 && strcmp(desc, "(Ljava/lang/String;)I") == 0) {
      *out = jc_string_to_int(args[0]);
      return 1;
    }
    if (strcmp(name, "toString") == 0 && strcmp(desc, "(I)Ljava/lang/String;") == 0) {
      *out = jc_int_to_string((int32_t)args[0]);
      return 1;
    }
    if (strcmp(name, "valueOf") == 0 && strcmp(desc, "(I)Ljava/lang/Integer;") == 0) {
      jc_class *bk = jc_class_for_name("java/lang/Integer");
      *out = jc_box(bk, (int32_t)args[0]);
      return 1;
    }
  }
  if (strcmp(cn, "java/lang/Long") == 0) {
    if (strcmp(name, "parseLong") == 0 && strcmp(desc, "(Ljava/lang/String;)J") == 0) {
      *out = jc_string_to_long(args[0]);
      return 1;
    }
    if (strcmp(name, "toString") == 0 && strcmp(desc, "(J)Ljava/lang/String;") == 0) {
      *out = jc_long_to_string(args[0]);
      return 1;
    }
    if (strcmp(name, "valueOf") == 0 && strcmp(desc, "(J)Ljava/lang/Long;") == 0) {
      jc_class *bk = jc_class_for_name("java/lang/Long");
      *out = jc_box(bk, args[0]);
      return 1;
    }
  }
  if (strcmp(cn, "java/lang/Math") == 0) {
    if (strcmp(name, "abs") == 0 && strcmp(desc, "(I)I") == 0) {
      *out = jc_math_abs_i((int32_t)args[0]);
      return 1;
    }
    if (strcmp(name, "abs") == 0 && strcmp(desc, "(J)J") == 0) {
      *out = jc_math_abs_l(args[0]);
      return 1;
    }
    if (strcmp(name, "max") == 0 && strcmp(desc, "(II)I") == 0) {
      *out = jc_math_max_i((int32_t)args[0], (int32_t)args[1]);
      return 1;
    }
    if (strcmp(name, "min") == 0 && strcmp(desc, "(II)I") == 0) {
      *out = jc_math_min_i((int32_t)args[0], (int32_t)args[1]);
      return 1;
    }
  }
  return 0;
}

static int mh_builtin_virtual_call(jc_class *owner, const char *name, const char *desc,
                                   int64_t *args, int64_t *out) {
  int64_t recv = args[0];
  const char *cn = owner != NULL && owner->name != NULL ? owner->name : "";
  /* Object methods work for every receiver. */
  if (strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) {
    *out = jc_obj_toString(recv);
    return 1;
  }
  if (strcmp(name, "hashCode") == 0 && strcmp(desc, "()I") == 0) {
    *out = jc_obj_hashCode(recv);
    return 1;
  }
  if (strcmp(name, "equals") == 0 && strcmp(desc, "(Ljava/lang/Object;)Z") == 0) {
    *out = jc_obj_equals(recv, args[1]);
    return 1;
  }
  if (strcmp(name, "getClass") == 0 && strcmp(desc, "()Ljava/lang/Class;") == 0) {
    *out = jc_obj_class(recv);
    return 1;
  }
  if (strcmp(cn, "java/lang/String") == 0) {
    if (strcmp(name, "length") == 0 && strcmp(desc, "()I") == 0) {
      *out = jc_str_length(recv);
      return 1;
    }
    if (strcmp(name, "charAt") == 0 && strcmp(desc, "(I)C") == 0) {
      *out = jc_str_charAt(recv, (int32_t)args[1]);
      return 1;
    }
    if (strcmp(name, "isEmpty") == 0 && strcmp(desc, "()Z") == 0) {
      *out = jc_str_isEmpty(recv);
      return 1;
    }
    if (strcmp(name, "hashCode") == 0 && strcmp(desc, "()I") == 0) {
      *out = jc_str_hashCode(recv);
      return 1;
    }
    if (strcmp(name, "equals") == 0 && strcmp(desc, "(Ljava/lang/Object;)Z") == 0) {
      *out = jc_str_equals(recv, args[1]);
      return 1;
    }
    if (strcmp(name, "concat") == 0 && strcmp(desc, "(Ljava/lang/String;)Ljava/lang/String;") == 0) {
      *out = jc_str_concat(recv, args[1]);
      return 1;
    }
    if (strcmp(name, "substring") == 0 && strcmp(desc, "(I)Ljava/lang/String;") == 0) {
      *out = jc_str_substring_from(recv, (int32_t)args[1]);
      return 1;
    }
    if (strcmp(name, "substring") == 0 && strcmp(desc, "(II)Ljava/lang/String;") == 0) {
      *out = jc_str_substring(recv, (int32_t)args[1], (int32_t)args[2]);
      return 1;
    }
    if (strcmp(name, "toUpperCase") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) {
      *out = jc_str_toUpperCase(recv);
      return 1;
    }
    if (strcmp(name, "toLowerCase") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) {
      *out = jc_str_toLowerCase(recv);
      return 1;
    }
    if (strcmp(name, "trim") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) {
      *out = jc_str_trim(recv);
      return 1;
    }
    if (strcmp(name, "startsWith") == 0 && strcmp(desc, "(Ljava/lang/String;)Z") == 0) {
      *out = jc_str_startsWith(recv, args[1], 0);
      return 1;
    }
    if (strcmp(name, "endsWith") == 0 && strcmp(desc, "(Ljava/lang/String;)Z") == 0) {
      *out = jc_str_endsWith(recv, args[1]);
      return 1;
    }
    if (strcmp(name, "startsWith") == 0 && strcmp(desc, "(Ljava/lang/String;I)Z") == 0) {
      *out = jc_str_startsWith(recv, args[1], (int32_t)args[2]);
      return 1;
    }
    if (strcmp(name, "indexOf") == 0 && strcmp(desc, "(Ljava/lang/String;)I") == 0) {
      *out = jc_str_indexOf_str(recv, args[1], 0);
      return 1;
    }
    if (strcmp(name, "indexOf") == 0 && strcmp(desc, "(Ljava/lang/String;I)I") == 0) {
      *out = jc_str_indexOf_str(recv, args[1], (int32_t)args[2]);
      return 1;
    }
    if (strcmp(name, "indexOf") == 0 && strcmp(desc, "(I)I") == 0) {
      *out = jc_str_indexOf_char(recv, (int32_t)args[1], 0);
      return 1;
    }
    if (strcmp(name, "indexOf") == 0 && strcmp(desc, "(II)I") == 0) {
      *out = jc_str_indexOf_char(recv, (int32_t)args[1], (int32_t)args[2]);
      return 1;
    }
    if (strcmp(name, "contains") == 0 && strcmp(desc, "(Ljava/lang/CharSequence;)Z") == 0) {
      *out = jc_string_contains(recv, args[1]);
      return 1;
    }
    if (strcmp(name, "compareTo") == 0 && strcmp(desc, "(Ljava/lang/String;)I") == 0) {
      *out = jc_str_compareTo(recv, args[1]);
      return 1;
    }
    if (strcmp(name, "equalsIgnoreCase") == 0 && strcmp(desc, "(Ljava/lang/String;)Z") == 0) {
      *out = jc_str_equalsIgnoreCase(recv, args[1]);
      return 1;
    }
    if (strcmp(name, "replace") == 0 && strcmp(desc, "(CC)Ljava/lang/String;") == 0) {
      *out = jc_str_replace_char(recv, (int32_t)args[1], (int32_t)args[2]);
      return 1;
    }
    if (strcmp(name, "replace") == 0 && strcmp(desc, "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/lang/String;") == 0) {
      *out = jc_str_replace_str(recv, args[1], args[2]);
      return 1;
    }
    if (strcmp(name, "toCharArray") == 0 && strcmp(desc, "()[C") == 0) {
      *out = jc_str_toCharArray(recv);
      return 1;
    }
  }
  if (strcmp(cn, "java/lang/StringBuilder") == 0 || strcmp(cn, "java/lang/StringBuffer") == 0) {
    if (strcmp(name, "length") == 0 && strcmp(desc, "()I") == 0) {
      *out = jc_sb_length(recv);
      return 1;
    }
    if (strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) {
      *out = jc_sb_to_string(recv);
      return 1;
    }
    if (strcmp(name, "append") == 0 && strstr(desc, "Ljava/lang/String;") != NULL) {
      jc_sb_append_str(recv, args[1]);
      *out = recv;
      return 1;
    }
    if (strcmp(name, "append") == 0 && strstr(desc, ")Ljava/lang/StringBuilder;") != NULL) {
      if (strcmp(desc, "(I)Ljava/lang/StringBuilder;") == 0) jc_sb_append_int(recv, (int32_t)args[1]);
      else if (strcmp(desc, "(J)Ljava/lang/StringBuilder;") == 0) jc_sb_append_long(recv, args[1]);
      else if (strcmp(desc, "(C)Ljava/lang/StringBuilder;") == 0) jc_sb_append_char(recv, (int32_t)args[1]);
      else if (strcmp(desc, "(Z)Ljava/lang/StringBuilder;") == 0) jc_sb_append_bool(recv, (int32_t)args[1]);
      else if (strcmp(desc, "(F)Ljava/lang/StringBuilder;") == 0) jc_sb_append_float(recv, args[1]);
      else if (strcmp(desc, "(D)Ljava/lang/StringBuilder;") == 0) jc_sb_append_double(recv, args[1]);
      else if (strcmp(desc, "(Ljava/lang/Object;)Ljava/lang/StringBuilder;") == 0) jc_sb_append_obj(recv, args[1]);
      else return 0;
      *out = recv;
      return 1;
    }
    if (strcmp(name, "reverse") == 0) {
      jc_sb_reverse(recv);
      *out = recv;
      return 1;
    }
  }
  return 0;
}

static int mh_builtin_supported(jc_class *owner, const char *name, const char *desc,
                                int is_static) {
  const char *cn = owner != NULL && owner->name != NULL ? owner->name : "";
  if (!is_static) {
    if ((strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) ||
        (strcmp(name, "hashCode") == 0 && strcmp(desc, "()I") == 0) ||
        (strcmp(name, "equals") == 0 && strcmp(desc, "(Ljava/lang/Object;)Z") == 0) ||
        (strcmp(name, "getClass") == 0 && strcmp(desc, "()Ljava/lang/Class;") == 0))
      return 1;
    if (strcmp(cn, "java/lang/String") == 0) {
      static const char *const d1[] = {
        "()I", "(I)C", "()Z", "()I", "(Ljava/lang/Object;)Z",
        "(Ljava/lang/String;)Ljava/lang/String;", "(I)Ljava/lang/String;",
        "(II)Ljava/lang/String;", "()Ljava/lang/String;", "()Ljava/lang/String;",
        "()Ljava/lang/String;", "(Ljava/lang/String;)Z", "(Ljava/lang/String;)Z",
        "(Ljava/lang/String;I)Z", "(Ljava/lang/String;)I", "(Ljava/lang/String;I)I",
        "(I)I", "(II)I", "(Ljava/lang/CharSequence;)Z", "(Ljava/lang/String;)I",
        "(Ljava/lang/String;)Z", "(CC)Ljava/lang/String;",
        "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/lang/String;", "()[C", NULL};
      for (int i = 0; d1[i] != NULL; i++) if (strcmp(desc, d1[i]) == 0) {
        /* A few descriptors repeat; make sure the name is one of the covered ones. */
        static const char *const n1[] = {
          "length", "charAt", "isEmpty", "hashCode", "equals", "concat",
          "substring", "substring", "toUpperCase", "toLowerCase", "trim",
          "startsWith", "endsWith", "startsWith", "indexOf", "indexOf",
          "indexOf", "indexOf", "contains", "compareTo", "equalsIgnoreCase",
          "replace", "replace", "toCharArray"};
        if (strcmp(name, n1[i]) == 0) return 1;
      }
      return 0;
    }
    if (strcmp(cn, "java/lang/StringBuilder") == 0 || strcmp(cn, "java/lang/StringBuffer") == 0) {
      if (strcmp(name, "length") == 0 && strcmp(desc, "()I") == 0) return 1;
      if (strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0) return 1;
      if (strcmp(name, "reverse") == 0) return 1;
      if (strcmp(name, "append") == 0) return 1;
      return 0;
    }
    return 0;
  }
  if (strcmp(cn, "java/lang/String") == 0 && strcmp(name, "valueOf") == 0) {
    return strcmp(desc, "(Ljava/lang/Object;)Ljava/lang/String;") == 0 ||
           strcmp(desc, "(I)Ljava/lang/String;") == 0 ||
           strcmp(desc, "(J)Ljava/lang/String;") == 0 ||
           strcmp(desc, "(Z)Ljava/lang/String;") == 0 ||
           strcmp(desc, "(C)Ljava/lang/String;") == 0 ||
           strcmp(desc, "(F)Ljava/lang/String;") == 0 ||
           strcmp(desc, "(D)Ljava/lang/String;") == 0 ||
           strcmp(desc, "([C)Ljava/lang/String;") == 0;
  }
  if (strcmp(cn, "java/lang/Boolean") == 0)
    return strcmp(name, "parseBoolean") == 0 && strcmp(desc, "(Ljava/lang/String;)Z") == 0;
  if (strcmp(cn, "java/lang/Integer") == 0) {
    return (strcmp(name, "parseInt") == 0 && strcmp(desc, "(Ljava/lang/String;)I") == 0) ||
           (strcmp(name, "toString") == 0 && strcmp(desc, "(I)Ljava/lang/String;") == 0) ||
           (strcmp(name, "valueOf") == 0 && strcmp(desc, "(I)Ljava/lang/Integer;") == 0);
  }
  if (strcmp(cn, "java/lang/Long") == 0) {
    return (strcmp(name, "parseLong") == 0 && strcmp(desc, "(Ljava/lang/String;)J") == 0) ||
           (strcmp(name, "toString") == 0 && strcmp(desc, "(J)Ljava/lang/String;") == 0) ||
           (strcmp(name, "valueOf") == 0 && strcmp(desc, "(J)Ljava/lang/Long;") == 0);
  }
  if (strcmp(cn, "java/lang/Math") == 0) {
    return (strcmp(name, "abs") == 0 && (strcmp(desc, "(I)I") == 0 || strcmp(desc, "(J)J") == 0)) ||
           (strcmp(name, "max") == 0 && strcmp(desc, "(II)I") == 0) ||
           (strcmp(name, "min") == 0 && strcmp(desc, "(II)I") == 0);
  }
  return 0;
}

typedef struct {
  int64_t target;
  int64_t *args;
  int nargs;
} MhCallCtx;

static int64_t mh_call_ctx(void *p);
static int64_t mh_invoke_raw(int64_t mh_obj, int64_t *args, int nargs);

static int64_t mh_invoke_with_desc(int64_t mh_obj, const char *call_desc,
                                   int64_t *call_args, int call_n, int exact) {
  MhState *st = mh_handle_state(mh_obj);
  MhSig call_sig;
  if (!mh_parse_sig_desc(call_desc, &call_sig))
    mh_wrong_type("bad call site descriptor");
  if (exact) {
    char *hdesc = mh_sig_desc_of(&st->sig);
    if (!mh_desc_equal(hdesc, call_desc))
      mh_wrong_type("call site type does not match method handle type");
    if (st->op == MH_OP_VARARGS && st->sig.nparams > 0) {
      /* Varargs collectors also accept trailing element arguments. */
      int fixed = st->sig.nparams - 1;
      if (call_n == st->sig.nparams &&
          mh_desc_equal(call_sig.params[call_n - 1], st->sig.params[fixed])) {
        return mh_invoke_raw(mh_obj, call_args, call_n);
      }
      if (call_n >= fixed) {
        jc_class *ak = jc_class_for_name(st->array_desc);
        int32_t len = call_n - fixed;
        void *arr = jc_newarray(ak, len, mh_elem_size_from_desc(st->array_desc));
        int kind = mh_array_kind_from_desc(st->array_desc);
        for (int32_t i = 0; i < len; i++) {
          const char *ct = call_sig.params[fixed + i];
          int64_t v = mh_convert_type(ct, st->elem_desc, call_args[fixed + i]);
          jc_arr_store(arr, i, v, kind);
        }
        int64_t cargs[MH_MAX_PARAMS];
        for (int i = 0; i < fixed; i++) cargs[i] = call_args[i];
        cargs[fixed] = (int64_t)(intptr_t)arr;
        int64_t res = mh_invoke_raw(st->target, cargs, fixed + 1);
        return mh_convert_type(st->sig.ret, call_sig.ret, res);
      }
    }
    if (call_n != st->sig.nparams)
      mh_wrong_type("wrong argument count");
    int64_t res = mh_invoke_raw(mh_obj, call_args, call_n);
    return mh_convert_type(st->sig.ret, call_sig.ret, res);
  }
  if (st->op == MH_OP_VARARGS && st->sig.nparams > 0) {
    int fixed = st->sig.nparams - 1;
    if (call_n == st->sig.nparams &&
        mh_desc_equal(call_sig.params[call_n - 1], st->sig.params[fixed])) {
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < call_n; i++)
        cargs[i] = mh_convert_type(call_sig.params[i], st->sig.params[i], call_args[i]);
      int64_t res = mh_invoke_raw(mh_obj, cargs, call_n);
      return mh_convert_type(st->sig.ret, call_sig.ret, res);
    }
    if (call_n >= fixed) {
      jc_class *ak = jc_class_for_name(st->array_desc);
      int32_t len = call_n - fixed;
      void *arr = jc_newarray(ak, len, mh_elem_size_from_desc(st->array_desc));
      int kind = mh_array_kind_from_desc(st->array_desc);
      for (int32_t i = 0; i < len; i++) {
        int64_t v = mh_convert_type(call_sig.params[fixed + i], st->elem_desc, call_args[fixed + i]);
        jc_arr_store(arr, i, v, kind);
      }
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < fixed; i++)
        cargs[i] = mh_convert_type(call_sig.params[i], st->sig.params[i], call_args[i]);
      cargs[fixed] = (int64_t)(intptr_t)arr;
      int64_t res = mh_invoke_raw(st->target, cargs, fixed + 1);
      return mh_convert_type(st->sig.ret, call_sig.ret, res);
    }
  }
  if (call_n != st->sig.nparams)
    mh_wrong_type("wrong argument count");
  int64_t *hargs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(call_n > 0 ? call_n : 1));
  for (int i = 0; i < call_n; i++)
    hargs[i] = mh_convert_type(call_sig.params[i], st->sig.params[i], call_args[i]);
  int64_t res = mh_invoke_raw(mh_obj, hargs, call_n);
  return mh_convert_type(st->sig.ret, call_sig.ret, res);
}

static int64_t mh_invoke_raw(int64_t mh_obj, int64_t *args, int nargs) {
  MhState *st = mh_handle_state(mh_obj);
  switch (st->op) {
    case MH_OP_STATIC: {
      if (st->owner != NULL) jc_ensure_class(st->owner);
      return mh_call_fn(st->fn, args, nargs);
    }
    case MH_OP_VIRTUAL:
    case MH_OP_INTERFACE: {
      if (nargs < 1) mh_wrong_type("missing receiver");
      if (args[0] == 0) jc_throw_null();
      void *fn = mh_resolve_virtual_fn(st->owner, st->name, st->mdesc, args[0]);
      return mh_call_fn(fn, args, nargs);
    }
    case MH_OP_SPECIAL: {
      if (nargs < 1) mh_wrong_type("missing receiver");
      if (args[0] == 0) jc_throw_null();
      if (st->owner != NULL && (st->owner->access_flags & 0x0008) != 0)
        jc_ensure_class(st->owner);
      return mh_call_fn(st->fn, args, nargs);
    }
    case MH_OP_CTOR: {
      if (st->owner != NULL) jc_ensure_class(st->owner);
      void *obj = jc_alloc(st->owner);
      int64_t cargs[MH_MAX_PARAMS];
      cargs[0] = (int64_t)(intptr_t)obj;
      for (int i = 0; i < nargs; i++) cargs[i + 1] = args[i];
      mh_call_fn(st->fn, cargs, nargs + 1);
      return (int64_t)(intptr_t)obj;
    }
    case MH_OP_FIELD_GET: {
      if (args[0] == 0) jc_throw_null();
      if (st->owner != NULL && !jc_instanceof(args[0], st->owner)) jc_throw_classcast();
      int64_t v = *(int64_t *)((char *)(intptr_t)args[0] + st->field_offset);
      if (!mh_is_ref_desc(st->mdesc) && st->mdesc[0] != 'V')
        v = mh_norm_prim(st->mdesc[0], v);
      return v;
    }
    case MH_OP_FIELD_SET: {
      if (args[0] == 0) jc_throw_null();
      if (st->owner != NULL && !jc_instanceof(args[0], st->owner)) jc_throw_classcast();
      int64_t v = args[1];
      if (!mh_is_ref_desc(st->mdesc)) v = mh_norm_prim(st->mdesc[0], v);
      *(int64_t *)((char *)(intptr_t)args[0] + st->field_offset) = v;
      return 0;
    }
    case MH_OP_STATIC_FIELD_GET: {
      if (st->owner != NULL) jc_ensure_class(st->owner);
      jc_class *fcls = st->decl != NULL ? st->decl : st->owner;
      int32_t ordered = (st->access & 0x0040) != 0;
      int64_t v;
      if (mh_is_ref_desc(st->mdesc))
        v = ordered ? jc_static_get_in_ref_ordered(fcls, (void *)(intptr_t)st->field_addr)
                    : jc_static_get_in_ref(fcls, (void *)(intptr_t)st->field_addr);
      else
        v = ordered ? jc_static_get_in_ordered(fcls, (void *)(intptr_t)st->field_addr)
                    : jc_static_get_in(fcls, (void *)(intptr_t)st->field_addr);
      if (!mh_is_ref_desc(st->mdesc) && st->mdesc[0] != 'V')
        v = mh_norm_prim(st->mdesc[0], v);
      return v;
    }
    case MH_OP_STATIC_FIELD_SET: {
      if (st->owner != NULL) jc_ensure_class(st->owner);
      jc_class *fcls = st->decl != NULL ? st->decl : st->owner;
      int32_t ordered = (st->access & 0x0040) != 0;
      int64_t v = args[0];
      if (mh_is_ref_desc(st->mdesc)) {
        if (ordered) jc_static_put_in_ref_ordered(fcls, (void *)(intptr_t)st->field_addr, v);
        else jc_static_put_in_ref(fcls, (void *)(intptr_t)st->field_addr, v);
        return 0;
      }
      v = mh_norm_prim(st->mdesc[0], v);
      if (ordered) jc_static_put_in_ordered(fcls, (void *)(intptr_t)st->field_addr, v);
      else jc_static_put_in(fcls, (void *)(intptr_t)st->field_addr, v);
      return 0;
    }
    case MH_OP_ARRAY_GET:
    case MH_OP_ARRAY_SET: {
      if (args[0] == 0) jc_throw_null();
      int32_t idx = (int32_t)args[1];
      int kind = mh_array_kind_from_desc(st->array_desc);
      if (st->op == MH_OP_ARRAY_GET)
        return jc_arr_load((void *)(intptr_t)args[0], idx, kind);
      jc_arr_store((void *)(intptr_t)args[0], idx, args[2], kind);
      return 0;
    }
    case MH_OP_BUILTIN_VIRTUAL: {
      if (nargs < 1) mh_wrong_type("missing receiver");
      if (args[0] == 0) jc_throw_null();
      void *fn = mh_resolve_virtual_fn_opt(st->owner, st->name, st->mdesc, args[0]);
      if (fn != NULL) return mh_call_fn(fn, args, nargs);
      int64_t out = 0;
      if (!mh_builtin_virtual_call(st->owner, st->name, st->mdesc, args, &out))
        mh_throw("java/lang/AbstractMethodError", st->name);
      return out;
    }
    case MH_OP_BUILTIN_STATIC: {
      int64_t out = 0;
      if (st->owner != NULL) jc_ensure_class(st->owner);
      if (!mh_builtin_static_call(st->owner, st->name, st->mdesc, args, &out))
        mh_throw("java/lang/UnsatisfiedLinkError", st->name);
      return out;
    }
    case MH_OP_ARRAY_LENGTH: {
      if (args[0] == 0) jc_throw_null();
      return ((jc_array *)(intptr_t)args[0])->length;
    }
    case MH_OP_ARRAY_NEW: {
      jc_class *ak = jc_class_for_name(st->array_desc);
      if (ak == NULL) mh_illegal_arg("unknown array class");
      int32_t len = (int32_t)args[0];
      return (int64_t)(intptr_t)jc_newarray(ak, len, mh_elem_size_from_desc(st->array_desc));
    }
    case MH_OP_CONSTANT:
      return st->value;
    case MH_OP_IDENTITY:
      return args[0];
    case MH_OP_ZERO:
    case MH_OP_ZERO_ARGS:
      return 0;
    case MH_OP_INSERT: {
      int64_t cargs[MH_MAX_PARAMS];
      int cn = 0;
      int pos = st->pos;
      for (int i = 0; i < pos; i++) cargs[cn++] = args[i];
      for (int i = 0; i < st->aux; i++) cargs[cn++] = st->inserted[i];
      for (int i = pos; i < nargs; i++) cargs[cn++] = args[i];
      return mh_invoke_raw(st->target, cargs, cn);
    }
    case MH_OP_FILTER: {
      MhState *tst = mh_handle_state(st->target);
      int64_t cargs[MH_MAX_PARAMS];
      int ci = 0, ai = 0;
      for (int32_t i = 0; i < st->pos; i++) cargs[ci++] = args[ai++];
      for (int32_t f = 0; f < st->nfilters; f++) {
        int64_t fh = st->filters[f];
        int32_t tparam = st->pos + f;
        if (fh == 0) {
          cargs[ci++] = args[ai++];
          continue;
        }
        MhState *fst = mh_handle_state(fh);
        int k = fst->sig.nparams;
        if (k == 0) {
          cargs[ci++] = mh_invoke_raw(fh, NULL, 0);
        } else {
          int64_t fargs[MH_MAX_PARAMS];
          for (int j = 0; j < k; j++) fargs[j] = args[ai++];
          cargs[ci++] = mh_invoke_raw(fh, fargs, k);
        }
        (void)tparam;
      }
      for (int32_t i = st->pos + st->nfilters; i < tst->sig.nparams; i++)
        cargs[ci++] = args[ai++];
      return mh_invoke_raw(st->target, cargs, ci);
    }
    case MH_OP_GUARD: {
      MhState *test = mh_handle_state(st->target3);
      int64_t tv = mh_invoke_raw(st->target3, args, test->sig.nparams);
      if (tv != 0) return mh_invoke_raw(st->target, args, nargs);
      return mh_invoke_raw(st->target2, args, nargs);
    }
    case MH_OP_FOLD: {
      MhState *tst = mh_handle_state(st->target);
      MhState *cst = mh_handle_state(st->target2);
      int pos = st->pos;
      int k = cst->sig.nparams;
      int64_t fargs[MH_MAX_PARAMS];
      for (int i = 0; i < k; i++) fargs[i] = args[pos + i];
      if (st->aux2) {
        mh_invoke_raw(st->target2, fargs, k);
        return mh_invoke_raw(st->target, args, nargs);
      }
      int64_t cv = mh_invoke_raw(st->target2, fargs, k);
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < pos; i++) cargs[i] = args[i];
      cargs[pos] = cv;
      for (int i = pos; i < tst->sig.nparams - 1; i++) cargs[i + 1] = args[i];
      return mh_invoke_raw(st->target, cargs, tst->sig.nparams);
    }
    case MH_OP_COLLECT: {
      MhState *tst = mh_handle_state(st->target);
      MhState *cst = mh_handle_state(st->target2);
      int pos = st->pos;
      int k = cst->sig.nparams;
      int64_t fargs[MH_MAX_PARAMS];
      for (int i = 0; i < k; i++) fargs[i] = args[pos + i];
      int64_t cv = mh_invoke_raw(st->target2, fargs, k);
      int64_t cargs[MH_MAX_PARAMS];
      if (st->aux2) {
        for (int i = 0; i < pos; i++) cargs[i] = args[i];
        for (int i = pos; i < tst->sig.nparams; i++) cargs[i] = args[pos + k + (i - pos)];
        return mh_invoke_raw(st->target, cargs, tst->sig.nparams);
      }
      for (int i = 0; i < pos; i++) cargs[i] = args[i];
      cargs[pos] = cv;
      for (int i = pos + 1; i < tst->sig.nparams; i++) cargs[i] = args[pos + k + (i - pos - 1)];
      return mh_invoke_raw(st->target, cargs, tst->sig.nparams);
    }
    case MH_OP_SPREAD: {
      MhState *tst = mh_handle_state(st->target);
      int pos = st->pos;
      int len = st->aux;
      int64_t arr = args[pos];
      if (arr == 0) jc_throw_null();
      jc_array *a = (jc_array *)(intptr_t)arr;
      if (len < 0) len = a->length;
      if (a->length < len) {
        jc_class *ek = jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException");
        mh_throw(ek != NULL ? ek->name : "java/lang/ArrayIndexOutOfBoundsException",
                 "array shorter than spread length");
      }
      int kind = mh_array_kind_from_desc(st->array_desc);
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < pos; i++) cargs[i] = args[i];
      for (int i = 0; i < len; i++)
        cargs[pos + i] = jc_arr_load((void *)(intptr_t)arr, i, kind);
      int after_new = pos + 1;
      for (int i = pos + len; i < tst->sig.nparams; i++)
        cargs[i] = args[after_new + (i - (pos + len))];
      return mh_invoke_raw(st->target, cargs, tst->sig.nparams);
    }
    case MH_OP_COLLECT_ARRAY: {
      MhState *tst = mh_handle_state(st->target);
      int pos = st->pos;
      int len = st->aux;
      jc_class *ak = jc_class_for_name(st->array_desc);
      if (ak == NULL) mh_illegal_arg("unknown array class");
      void *arr = jc_newarray(ak, len, mh_elem_size_from_desc(st->array_desc));
      int kind = mh_array_kind_from_desc(st->array_desc);
      for (int i = 0; i < len; i++)
        jc_arr_store(arr, i, args[pos + i], kind);
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < pos; i++) cargs[i] = args[i];
      cargs[pos] = (int64_t)(intptr_t)arr;
      for (int i = pos + 1; i < tst->sig.nparams; i++)
        cargs[i] = args[pos + len + (i - pos - 1)];
      return mh_invoke_raw(st->target, cargs, tst->sig.nparams);
    }
    case MH_OP_VARARGS:
      return mh_invoke_raw(st->target, args, nargs);
    case MH_OP_ASTYPE: {
      MhState *tst = mh_handle_state(st->target);
      int64_t *cargs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(nargs > 0 ? nargs : 1));
      for (int i = 0; i < nargs; i++)
        cargs[i] = mh_convert_type_mode(st->sig.params[i], tst->sig.params[i], args[i],
                                        st->explicit_cast);
      int64_t res = mh_invoke_raw(st->target, cargs, nargs);
      return mh_convert_type_mode(tst->sig.ret, st->sig.ret, res, st->explicit_cast);
    }
    case MH_OP_CALLSITE: {
      int64_t site = st->callsite;
      MhCallSite *cs = *(MhCallSite **)((char *)(intptr_t)site + 8);
      if (cs == NULL) jc_throw_null();
      int64_t target = cs->kind == 2 ? __atomic_load_n(&cs->target, __ATOMIC_SEQ_CST)
                                     : cs->target;
      if (target == 0) jc_throw_null();
      return mh_invoke_with_desc(target, st->invoker_desc, args, nargs, 0);
    }
    case MH_OP_INVOKER: {
      int64_t target = args[0];
      if (target == 0) jc_throw_null();
      return mh_invoke_with_desc(target, st->invoker_desc, args + 1, nargs - 1, st->aux2);
    }
    case MH_OP_SPREAD_INVOKER: {
      int64_t target = args[0];
      if (target == 0) jc_throw_null();
      int leading = st->aux;
      int64_t sp_args[MH_MAX_PARAMS];
      for (int i = 0; i < leading; i++) sp_args[i] = args[1 + i];
      int64_t arr = args[1 + leading];
      if (arr == 0) jc_throw_null();
      jc_array *a = (jc_array *)(intptr_t)arr;
      int total = 0;
      /* parse target type descriptor into caller arg slots */
      MhSig tsig;
      if (!mh_parse_sig_desc(st->invoker_desc, &tsig))
        mh_wrong_type("bad invoker type");
      for (int i = 0; i < leading && i < tsig.nparams; i++) total++;
      for (int i = leading; i < tsig.nparams; i++) {
        int ai = i - leading;
        int64_t obj = *(int64_t *)(a->data + (size_t)ai * 8);
        sp_args[i] = mh_unbox_to(obj, tsig.params[i]);
        total++;
      }
      return mh_invoke_with_desc(target, st->invoker_desc, sp_args, total, 0);
    }
    case MH_OP_FILTER_RETURN: {
      MhState *tst = mh_handle_state(st->target);
      MhState *fst = mh_handle_state(st->target2);
      int64_t tr = mh_invoke_raw(st->target, args, nargs);
      if (mh_desc_equal(tst->sig.ret, "V"))
        return mh_invoke_raw(st->target2, NULL, 0);
      int64_t fargs[1] = { tr };
      (void)fst;
      return mh_invoke_raw(st->target2, fargs, 1);
    }
    case MH_OP_DROP: {
      int64_t cargs[MH_MAX_PARAMS];
      int pos = st->pos;
      int n = st->aux;
      MhState *tst = mh_handle_state(st->target);
      for (int i = 0; i < pos; i++) cargs[i] = args[i];
      for (int i = pos; i < tst->sig.nparams; i++) cargs[i] = args[i + n];
      return mh_invoke_raw(st->target, cargs, tst->sig.nparams);
    }
    case MH_OP_PERMUTE: {
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < st->nreorder; i++) cargs[i] = args[st->reorder[i]];
      return mh_invoke_raw(st->target, cargs, st->nreorder);
    }
    case MH_OP_CATCH: {
      MhCallCtx ctx = { st->target, args, nargs };
      int64_t res = 0, exc = 0;
      if (!jc_catch_java_call(mh_call_ctx, &ctx, &res, &exc)) return res;
      if (exc != 0 && jc_instanceof(exc, st->owner)) {
        MhState *hst = mh_handle_state(st->target2);
        int64_t hargs[MH_MAX_PARAMS];
        hargs[0] = exc;
        for (int i = 1; i < hst->sig.nparams; i++) hargs[i] = args[i - 1];
        return mh_invoke_raw(st->target2, hargs, hst->sig.nparams);
      }
      if (exc != 0) jc_throw(exc);
      return res;
    }
    case MH_OP_THROW: {
      if (args[0] == 0) jc_throw_null();
      jc_throw(args[0]);
      return 0;
    }
    case MH_OP_DROP_RETURN: {
      mh_invoke_raw(st->target, args, nargs);
      return 0;
    }
    case MH_OP_TABLE_SWITCH: {
      int32_t sel = (int32_t)args[0];
      int64_t h = (sel >= 0 && sel < st->nhandles) ? st->handles[sel] : st->target;
      return mh_invoke_raw(h, args, nargs);
    }
    case MH_OP_LOOP: {
      MhLoop *lp = st->loop;
      int64_t vars[MH_MAX_PARAMS] = {0};
      int64_t ea[MH_MAX_PARAMS] = {0};
      for (int i = 0; i < lp->nargs; i++) ea[i] = args[i];
      for (int i = 0; i < lp->nclauses; i++) {
        int64_t rv = mh_invoke_raw(lp->init[i], ea, lp->nargs);
        if (lp->var_index[i] >= 0) vars[lp->var_index[i]] = rv;
      }
      for (;;) {
        for (int i = 0; i < lp->nclauses; i++) {
          int64_t ca[2 * MH_MAX_PARAMS];
          int cn = 0;
          for (int j = 0; j < lp->nvars; j++) ca[cn++] = vars[j];
          for (int j = 0; j < lp->nargs; j++) ca[cn++] = ea[j];
          int64_t sv = mh_invoke_raw(lp->step[i], ca, cn);
          if (lp->var_index[i] >= 0) vars[lp->var_index[i]] = sv;
          cn = 0;
          for (int j = 0; j < lp->nvars; j++) ca[cn++] = vars[j];
          for (int j = 0; j < lp->nargs; j++) ca[cn++] = ea[j];
          if (!mh_invoke_raw(lp->pred[i], ca, cn)) {
            return mh_invoke_raw(lp->fini[i], ca, cn);
          }
        }
      }
    }
    case MH_OP_COUNTED_LOOP: {
      int64_t s = mh_invoke_raw(st->target2, args, st->aux2);
      int64_t e = mh_invoke_raw(st->target3, args, st->aux2);
      int64_t v = mh_invoke_raw(st->callsite, args, st->aux2);
      for (int32_t i = (int32_t)s; i < (int32_t)e; i++) {
        int64_t ba[MH_MAX_PARAMS];
        int bn = 0;
        if (st->aux) ba[bn++] = v;
        ba[bn++] = (int64_t)i;
        for (int j = 0; j < st->aux2; j++) ba[bn++] = args[j];
        v = mh_invoke_raw(st->target, ba, bn);
      }
      return st->aux ? v : 0;
    }
    case MH_OP_ITERATED_LOOP: {
      jc_class *iter_iface = jc_class_for_name("java/util/Iterator");
      jc_class *iterable_iface = jc_class_for_name("java/lang/Iterable");
      int64_t it = 0;
      if (st->target3 != 0) {
        it = mh_invoke_raw(st->target3, args, st->aux2);
      } else {
        if (st->aux2 < 1 || args[0] == 0) jc_throw_null();
        jc_class *rk = jc_class_of(args[0]);
        void *fn = jc_itab_lookup_opt(rk, iterable_iface, "iterator",
                                      "()Ljava/util/Iterator;");
        if (fn == NULL)
          fn = mh_resolve_virtual_fn(iterable_iface, "iterator",
                                     "()Ljava/util/Iterator;", args[0]);
        it = mh_call_fn(fn, args, 1);
      }
      if (it == 0) jc_throw_null();
      int64_t v = mh_invoke_raw(st->target2, args, st->aux2);
      jc_class *ik = jc_class_of(it);
      void *has_fn = jc_itab_lookup_opt(ik, iter_iface, "hasNext", "()Z");
      void *next_fn = jc_itab_lookup_opt(ik, iter_iface, "next", "()Ljava/lang/Object;");
      if (has_fn == NULL || next_fn == NULL)
        mh_throw("java/lang/AbstractMethodError", "Iterator");
      for (;;) {
        int64_t one = it;
        if (!mh_call_fn(has_fn, &one, 1)) break;
        int64_t elem = mh_call_fn(next_fn, &one, 1);
        elem = mh_convert_type("Ljava/lang/Object;", st->elem_desc, elem);
        int64_t ba[MH_MAX_PARAMS];
        int bn = 0;
        if (st->aux) ba[bn++] = v;
        ba[bn++] = elem;
        for (int j = 0; j < st->aux2; j++) ba[bn++] = args[j];
        v = mh_invoke_raw(st->target, ba, bn);
      }
      return st->aux ? v : 0;
    }
    case MH_OP_TRY_FINALLY: {
      MhCallCtx ctx = { st->target, args, nargs };
      int64_t res = 0, exc = 0;
      int threw = jc_catch_java_call(mh_call_ctx, &ctx, &res, &exc);
      (void)threw;
      MhState *cst = mh_handle_state(st->target2);
      int has_res = !mh_desc_equal(cst->sig.ret, "V");
      int64_t ca[MH_MAX_PARAMS];
      int cn = 0;
      if (exc != 0 && cst->sig.nparams > 0) {
        jc_class *pk = mh_class_of_desc(cst->sig.params[0]);
        ca[cn++] = pk != NULL ? jc_checkcast(exc, pk) : exc;
      } else {
        ca[cn++] = exc;
      }
      if (has_res) ca[cn++] = res;
      int extra = cst->sig.nparams - cn;
      for (int i = 0; i < extra; i++) ca[cn++] = args[i];
      int64_t cr = mh_invoke_raw(st->target2, ca, cn);
      if (exc != 0) jc_throw(exc);
      return has_res ? cr : 0;
    }
    case MH_OP_VARHANDLE_INVOKER: {
      int64_t vh = args[0];
      int64_t va[8] = {0, 0, 0, 0, 0, 0, 0, 0};
      for (int i = 1; i < nargs && i - 1 < 8; i++) va[i - 1] = args[i];
      return jc_varhandle_invoke_mode(vh, va[0], va[1], va[2], va[3],
                                      va[4], va[5], va[6], va[7],
                                      st->aux, st->invoker_desc, st->aux2);
    }
    case MH_OP_INFO:
      return st->callsite;
    case MH_OP_VARHANDLE: {
      int64_t va[8] = {0, 0, 0, 0, 0, 0, 0, 0};
      for (int i = 0; i < nargs && i < 8; i++) va[i] = args[i];
      return jc_varhandle_op(st->target, va[0], va[1], va[2], va[3],
                             va[4], va[5], va[6], va[7],
                             st->aux, st->array_desc);
    }
    case MH_OP_FOREIGN_DOWN:
      return jc_ffm_downcall_call(st->value, args, nargs);
    case MH_OP_DYNALINK:
      return jc_dynalink_handle_invoke(st->value, args, nargs);
    case MH_OP_LAMBDA_FACTORY: {
      MhLambdaSite *site = st->lambda_site;
      if (site == NULL || site->cls == NULL)
        mh_throw("java/lang/InternalError", "missing lambda site");
      jc_object *o = (jc_object *)jc_alloc(site->cls);
      if (o == NULL) mh_throw("java/lang/OutOfMemoryError", "Java heap space");
      memset((char *)o + 8, 0, (size_t)(site->cls->size > 8 ? site->cls->size - 8 : 8));
      *(MhLambdaSite **)((char *)o + 8) = site;
      for (int32_t i = 0; i < site->cap_count && i < nargs; i++)
        *(int64_t *)((char *)o + 16 + (size_t)i * 8) = args[i];
      return (int64_t)(intptr_t)o;
    }
  }
  mh_throw("java/lang/UnsupportedOperationException", "method handle operation");
  return 0;
}

/* ----------------------------------------------------------- invocation API */

int64_t jc_mh_invoke(int64_t mh, int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                     int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                     int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                     int64_t a12, int64_t a13, int64_t a14, int64_t a15,
                     const char *desc, int32_t exact) {
  int64_t args[16] = {a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15};
  if (mh == 0) jc_throw_null();
  if (desc == NULL) mh_wrong_type("missing descriptor");
  MhSig csig;
  if (!mh_parse_sig_desc(desc, &csig)) mh_wrong_type("bad descriptor");
  return mh_invoke_with_desc(mh, desc, args, csig.nparams, exact);
}

static int64_t mh_obj_to_raw(int64_t obj, const char *type) {
  if (mh_is_ref_desc(type)) {
    if (obj == 0) return 0;
    if (strcmp(type, "Ljava/lang/Object;") != 0) {
      jc_class *k = mh_class_of_desc(type);
      if (k != NULL) return jc_checkcast(obj, k);
    }
    return obj;
  }
  return mh_unbox_to(obj, type);
}

static int64_t mh_box_return(const char *type, int64_t raw) {
  if (type[0] == 'V') return 0;
  if (mh_is_ref_desc(type)) return raw;
  return mh_box_raw(type[0], raw);
}

int64_t jc_mh_invoke_array(int64_t mh, int64_t arr) {
  if (mh == 0) jc_throw_null();
  MhState *st = mh_handle_state(mh);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int n = a->length;
  if (st->op == MH_OP_VARARGS && st->sig.nparams > 0) {
    int fixed = st->sig.nparams - 1;
    if (n != st->sig.nparams) {
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < fixed && i < n; i++)
        cargs[i] = mh_obj_to_raw(*(int64_t *)(a->data + (size_t)i * 8), st->sig.params[i]);
      jc_class *ak = jc_class_for_name(st->array_desc);
      int32_t len = n - fixed;
      if (len < 0) len = 0;
      void *out = jc_newarray(ak, len, mh_elem_size_from_desc(st->array_desc));
      int kind = mh_array_kind_from_desc(st->array_desc);
      for (int32_t i = 0; i < len; i++) {
        int64_t obj = *(int64_t *)(a->data + (size_t)(fixed + i) * 8);
        jc_arr_store(out, i, mh_obj_to_raw(obj, st->elem_desc), kind);
      }
      cargs[fixed] = (int64_t)(intptr_t)out;
      int64_t res = mh_invoke_raw(st->target, cargs, fixed + 1);
      return mh_box_return(st->sig.ret, res);
    }
  }
  if (n != st->sig.nparams) mh_wrong_type("wrong argument count");
  int64_t cargs[MH_MAX_PARAMS];
  for (int i = 0; i < n; i++) {
    int64_t obj = *(int64_t *)(a->data + (size_t)i * 8);
    cargs[i] = mh_obj_to_raw(obj, st->sig.params[i]);
  }
  int64_t res = mh_invoke_raw(mh, cargs, n);
  return mh_box_return(st->sig.ret, res);
}

int64_t jc_mh_invoke_list(int64_t mh, int64_t list) {
  if (list == 0) jc_throw_null();
  jc_class *list_cls = jc_class_of(list);
  jc_class *iface = jc_class_for_name("java/util/List");
  int32_t size = 0;
  int64_t *items = NULL;
  void *size_fn = iface != NULL ? jc_itab_lookup_opt(list_cls, iface, "size", "()I") : NULL;
  void *get_fn = iface != NULL ? jc_itab_lookup_opt(list_cls, iface, "get", "(I)Ljava/lang/Object;") : NULL;
  if (size_fn != NULL && get_fn != NULL) {
    size = (int32_t)mh_call_fn(size_fn, &list, 1);
    items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(size > 0 ? size : 1));
    for (int32_t i = 0; i < size; i++) {
      int64_t idx = i;
      items[i] = mh_call_fn(get_fn, (int64_t[]){list, idx}, 2);
    }
  } else {
    size = jc_list_size(list);
    items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(size > 0 ? size : 1));
    for (int32_t i = 0; i < size; i++) items[i] = jc_list_get(list, i);
  }
  MhState *st = mh_handle_state(mh);
  if (st->op == MH_OP_VARARGS && st->sig.nparams > 0) {
    int fixed = st->sig.nparams - 1;
    if (size != st->sig.nparams) {
      int64_t cargs[MH_MAX_PARAMS];
      for (int i = 0; i < fixed && i < size; i++)
        cargs[i] = mh_obj_to_raw(items[i], st->sig.params[i]);
      jc_class *ak = jc_class_for_name(st->array_desc);
      int32_t len = size - fixed;
      if (len < 0) len = 0;
      void *out = jc_newarray(ak, len, mh_elem_size_from_desc(st->array_desc));
      int kind = mh_array_kind_from_desc(st->array_desc);
      for (int32_t i = 0; i < len; i++)
        jc_arr_store(out, i, mh_obj_to_raw(items[fixed + i], st->elem_desc), kind);
      cargs[fixed] = (int64_t)(intptr_t)out;
      int64_t res = mh_invoke_raw(st->target, cargs, fixed + 1);
      return mh_box_return(st->sig.ret, res);
    }
  }
  if (size != st->sig.nparams) mh_wrong_type("wrong argument count");
  int64_t cargs[MH_MAX_PARAMS];
  for (int i = 0; i < size; i++) cargs[i] = mh_obj_to_raw(items[i], st->sig.params[i]);
  int64_t res = mh_invoke_raw(mh, cargs, size);
  return mh_box_return(st->sig.ret, res);
}

/* ------------------------------------------------------------- Lookup API */

int64_t jc_mh_lookup(jc_class *caller) {
  return mh_new_lookup_obj(caller, NULL, MH_MODE_FULL);
}

int64_t jc_mh_public_lookup(void) {
  return mh_new_lookup_obj(jc_class_for_name("java/lang/Object"), NULL, MH_MODE_PUBLIC_LOOKUP);
}

static int mh_is_jdk_name(const char *name) {
  if (name == NULL) return 0;
  return strncmp(name, "java/", 5) == 0 || strncmp(name, "javax/", 6) == 0 ||
         strncmp(name, "jdk/", 4) == 0 || strncmp(name, "sun/", 4) == 0;
}

int64_t jc_mh_private_lookup_in(int64_t target, int64_t lookup) {
  if (target == 0) jc_throw_null();
  jc_class *tc = (jc_class *)(intptr_t)target;
  MhLookup *lk = mh_lookup_state(lookup);
  if ((lk->modes & (MH_MODE_PRIVATE | MH_MODE_MODULE)) != (MH_MODE_PRIVATE | MH_MODE_MODULE))
    mh_throw("java/lang/IllegalAccessException", "caller does not have PRIVATE and MODULE lookup mode");
  if (mh_is_jdk_name(tc->name) && !mh_is_jdk_name(lk->cls != NULL ? lk->cls->name : NULL))
    mh_throw("java/lang/IllegalAccessException", "module does not open package");
  return mh_new_lookup_obj(tc, lk->prev, MH_MODE_FULL & ~MH_MODE_ORIGINAL);
}

static int mh_same_module_class(jc_class *a, jc_class *b) {
  int ja = a != NULL && mh_is_jdk_name(a->name);
  int jb = b != NULL && mh_is_jdk_name(b->name);
  if (ja != jb) return 0;
  if (!ja) return 1;
  /* Approximate java.base as the common JDK module for core types. */
  const char *na = a->name, *nb = b->name;
  int a_base = strncmp(na, "java/lang/", 10) == 0;
  int b_base = strncmp(nb, "java/lang/", 10) == 0;
  return a_base == b_base;
}

int64_t jc_mh_lookup_in(int64_t lookup, int64_t target) {
  if (target == 0) jc_throw_null();
  MhLookup *lk = mh_lookup_state(lookup);
  jc_class *tc = (jc_class *)(intptr_t)target;
  if (tc == lk->cls) return lookup;
  int32_t modes = lk->modes;
  jc_class *prev = lk->prev;
  if (modes & MH_MODE_UNCONDITIONAL) {
    return mh_new_lookup_obj(tc, lk->prev, modes);
  }
  int same_module = mh_same_module_class(tc, lk->cls);
  if (jc_reflect_same_nest(tc, lk->cls)) {
    return mh_new_lookup_obj(tc, lk->prev, lk->modes & ~MH_MODE_ORIGINAL);
  }
  if (jc_reflect_same_package(tc, lk->cls)) {
    modes &= (MH_MODE_PUBLIC | MH_MODE_PACKAGE | MH_MODE_MODULE);
    if (!same_module) modes &= ~MH_MODE_MODULE;
    prev = same_module ? NULL : (lk->prev != NULL ? lk->prev : lk->cls);
  } else if ((tc->access_flags & 0x0001) != 0) {
    if (same_module) {
      modes &= (MH_MODE_PUBLIC | MH_MODE_MODULE);
      prev = NULL;
    } else {
      modes = MH_MODE_PUBLIC;
      prev = lk->prev != NULL ? lk->prev : lk->cls;
    }
  } else {
    modes = 0;
    prev = same_module ? NULL : (lk->prev != NULL ? lk->prev : lk->cls);
  }
  return mh_new_lookup_obj(tc, prev, modes);
}

int64_t jc_mh_lookup_drop(int64_t lookup, int32_t mode) {
  MhLookup *lk = mh_lookup_state(lookup);
  int32_t old = lk->modes;
  int32_t nm = old;
  if (mode == MH_MODE_PUBLIC) {
    nm = 0;
  } else if (old == MH_MODE_FULL) {
    if (mode == MH_MODE_PRIVATE) nm = MH_MODE_PUBLIC | MH_MODE_PACKAGE | MH_MODE_MODULE;
    else if (mode == MH_MODE_PROTECTED) nm = MH_MODE_PUBLIC | MH_MODE_PRIVATE | MH_MODE_PACKAGE | MH_MODE_MODULE;
    else if (mode == MH_MODE_PACKAGE) nm = MH_MODE_PUBLIC | MH_MODE_MODULE;
    else if (mode == MH_MODE_MODULE) nm = MH_MODE_PUBLIC;
    else if (mode == MH_MODE_ORIGINAL || mode == MH_MODE_UNCONDITIONAL)
      nm = MH_MODE_PUBLIC | MH_MODE_PRIVATE | MH_MODE_PACKAGE | MH_MODE_MODULE;
    else nm = old & ~mode & ~MH_MODE_ORIGINAL;
  } else {
    nm = old & ~mode & ~MH_MODE_ORIGINAL;
  }
  return mh_new_lookup_obj(lk->cls, lk->prev, nm);
}

int64_t jc_mh_lookup_class(int64_t lookup) {
  MhLookup *lk = mh_lookup_state(lookup);
  return (int64_t)(intptr_t)lk->cls;
}

int64_t jc_mh_lookup_prev_class(int64_t lookup) {
  MhLookup *lk = mh_lookup_state(lookup);
  return (int64_t)(intptr_t)lk->prev;
}

int64_t jc_mh_lookup_modes(int64_t lookup) { return mh_lookup_state(lookup)->modes; }

int64_t jc_mh_lookup_has_private(int64_t lookup) {
  return (mh_lookup_state(lookup)->modes & MH_MODE_PRIVATE) != 0;
}

int64_t jc_mh_lookup_has_full(int64_t lookup) {
  int32_t m = mh_lookup_state(lookup)->modes;
  return (m & MH_MODE_PRIVATE) != 0 && (m & MH_MODE_MODULE) != 0;
}

static void mh_class_data_name_check(int64_t name) {
  if (name == 0) jc_throw_null();
  char *s = mh_to_utf8(name);
  if (s == NULL || strcmp(s, "_") != 0)
    mh_illegal_arg("name must be \"_\"");
}

int64_t jc_mh_class_data(int64_t lookup, int64_t name, int64_t type) {
  mh_class_data_name_check(name);
  if (type == 0) jc_throw_null();
  MhLookup *lk = mh_lookup_state(lookup);
  if (lk->cls == NULL) return 0;
  int64_t data = jc_dynamic_class_data(lk->cls);
  if (data == 0) return 0;
  return jc_checkcast(data, (jc_class *)(intptr_t)type);
}

int64_t jc_mh_class_data_at(int64_t lookup, int64_t name, int64_t type, int32_t index) {
  mh_class_data_name_check(name);
  if (type == 0) jc_throw_null();
  MhLookup *lk = mh_lookup_state(lookup);
  if (lk->cls == NULL) return 0;
  int64_t data = jc_dynamic_class_data(lk->cls);
  if (data == 0) return 0;
  jc_class *iface = jc_class_for_name("java/util/List");
  if (iface == NULL || !jc_instanceof(data, iface))
    mh_throw("java/lang/ClassCastException", "class data is not a List");
  jc_class *list_cls = jc_class_of(data);
  void *get_fn = jc_itab_lookup_opt(list_cls, iface, "get", "(I)Ljava/lang/Object;");
  int64_t item;
  if (get_fn != NULL) {
    item = mh_call_fn(get_fn, (int64_t[]){data, (int64_t)index}, 2);
  } else {
    item = jc_list_get(data, index);
  }
  return jc_checkcast(item, (jc_class *)(intptr_t)type);
}

static void mh_dotted_name(const char *n, char *out, size_t cap) {
  if (n == NULL) n = "null";
  size_t k = 0;
  for (; n[k] && k + 1 < cap; k++) out[k] = n[k] == '/' ? '.' : n[k];
  out[k] = '\0';
}

int64_t jc_mh_lookup_toString(int64_t lookup) {
  MhLookup *lk = mh_lookup_state(lookup);
  char buf[768];
  char name[256];
  mh_dotted_name(lk->cls != NULL ? lk->cls->name : NULL, name, sizeof name);
  size_t n = 0;
  n += (size_t)snprintf(buf + n, sizeof buf - n, "%s", name);
  if (lk->prev != NULL && lk->prev->name != NULL) {
    char prev[256];
    mh_dotted_name(lk->prev->name, prev, sizeof prev);
    n += (size_t)snprintf(buf + n, sizeof buf - n, "/%s", prev);
  }
  int full = (lk->modes & MH_MODE_PRIVATE) != 0 && (lk->modes & MH_MODE_MODULE) != 0;
  const char *suffix = NULL;
  if (full) suffix = NULL;
  else if (lk->modes & MH_MODE_UNCONDITIONAL) suffix = "/publicLookup";
  else if (lk->modes == 0) suffix = "/noaccess";
  else if (lk->modes & MH_MODE_PRIVATE) suffix = "/private";
  else if (lk->modes & MH_MODE_PACKAGE) suffix = "/package";
  else if (lk->modes & MH_MODE_MODULE) suffix = "/module";
  else if (lk->modes & MH_MODE_PROTECTED) suffix = "/protected";
  else if (lk->modes & MH_MODE_PUBLIC) suffix = "/public";
  else suffix = "/noaccess";
  if (suffix != NULL) n += (size_t)snprintf(buf + n, sizeof buf - n, "%s", suffix);
  return jc_string_from_utf8(buf, (int32_t)n);
}

int64_t jc_mh_lookup_class_check(int64_t lookup, int64_t cls) {
  if (cls == 0) jc_throw_null();
  MhLookup *lk = mh_lookup_state(lookup);
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!mh_lookup_class_allowed(lk, k))
    mh_throw("java/lang/IllegalAccessException", "class is not accessible");
  return cls;
}

int64_t jc_mh_lookup_access_class(int64_t lookup, int64_t cls) {
  return jc_mh_lookup_class_check(lookup, cls);
}

int64_t jc_mh_lookup_ensure_initialized(int64_t lookup, int64_t cls) {
  jc_mh_lookup_class_check(lookup, cls);
  jc_ensure_class((jc_class *)(intptr_t)cls);
  return cls;
}

int64_t jc_mh_lookup_find_class(int64_t lookup, int64_t name) {
  if (name == 0) jc_throw_null();
  char *src = mh_to_utf8(name);
  char buf[512];
  size_t n = strlen(src);
  if (n >= sizeof buf) n = sizeof buf - 1;
  for (size_t i = 0; i < n; i++) buf[i] = src[i] == '.' ? '/' : src[i];
  buf[n] = '\0';
  jc_class *k = jc_class_for_name(buf);
  MhLookup *lk = mh_lookup_state(lookup);
  if ((lk->modes & MH_MODE_UNCONDITIONAL) && !mh_is_jdk_name(buf))
    k = NULL;
  if (k == NULL) mh_throw("java/lang/ClassNotFoundException", src);
  if (!mh_lookup_class_allowed(lk, k))
    mh_throw("java/lang/IllegalAccessException", "class is not accessible");
  return (int64_t)(intptr_t)k;
}

static int64_t mh_lookup_find_method_common(int64_t lookup, int64_t cls, int64_t name,
                                            int64_t type, int kind, int64_t special_caller) {
  if (cls == 0 || name == 0 || type == 0) jc_throw_null();
  MhLookup *lk = mh_lookup_state(lookup);
  jc_class *owner = (jc_class *)(intptr_t)cls;
  char *mname = mh_to_utf8(name);
  const char *mtdesc = mh_type_obj_desc(type);
  MhSig mt;
  if (!mh_parse_sig_desc(mtdesc, &mt)) mh_wrong_type("bad MethodType");
  if (kind == 7) {
    if (special_caller == 0) jc_throw_null();
    if (!(lk->modes & MH_MODE_PRIVATE))
      mh_throw("java/lang/IllegalAccessException", "no private access for invokespecial");
    jc_class *sc = (jc_class *)(intptr_t)special_caller;
    if (sc != lk->cls) {
      int iface_ok = owner != NULL && (owner->access_flags & 0x0200) != 0 &&
                     mh_class_assignable_from(sc, owner);
      if (!iface_ok)
        mh_throw("java/lang/IllegalAccessException", "no private access for invokespecial");
    }
  }
  if (kind == 8) { /* constructor */
    if (strcmp(mt.ret, "V") != 0)
      mh_throw("java/lang/NoSuchMethodException", mname);
    /* build ctor method descriptor */
    MhSig csig = mt;
    csig.ret = mh_strdup("V");
    char *mdesc = mh_build_desc(&csig);
    jc_reflect_method_info info;
    if (!mh_find_method(owner, "<init>", mdesc, 0, 1, &info))
      mh_throw("java/lang/NoSuchMethodException", mname);
    if (!mh_lookup_member_allowed(lk, info.declaring, info.access, owner))
      mh_throw("java/lang/IllegalAccessException", mname);
    if (info.fn == NULL)
      mh_throw("java/lang/NoSuchMethodException", mname);
    MhSig hs;
    memset(&hs, 0, sizeof hs);
    hs.nparams = mt.nparams;
    for (int i = 0; i < mt.nparams; i++) hs.params[i] = mt.params[i];
    hs.ret = mh_desc_of_class(owner);
    int64_t h = mh_new_handle(&hs);
    MhState *st = mh_handle_state(h);
    st->op = MH_OP_CTOR;
    st->owner = owner;
    st->decl = info.declaring;
    st->name = mh_strdup("<init>");
    st->mdesc = mh_strdup(mdesc);
    st->fn = info.fn;
    st->access = info.access;
    return h;
  }
  char *mdesc = mh_build_desc(&mt);
  int is_static_req = (kind == 6);
  int is_virtual_req = (kind == 5 || kind == 9 || kind == 7);
  jc_reflect_method_info info;
  jc_class *iface_owner = NULL;
  int found = mh_find_method_or_iface(owner, mname, mdesc,
                                      kind == 7 ? 1 : 1, 0, &info, &iface_owner);
  if (!found) {
    int is_static_req2 = (kind == 6);
    int is_virtual_req2 = (kind == 5 || kind == 9 || kind == 7);
    if (mh_builtin_supported(owner, mname, mdesc, is_static_req2)) {
      MhSig hs;
      memset(&hs, 0, sizeof hs);
      int off = 0;
      if (is_virtual_req2)
        hs.params[off++] = mh_desc_of_class(kind == 7 && special_caller != 0
                                                ? (jc_class *)(intptr_t)special_caller
                                                : owner);
      for (int i = 0; i < mt.nparams && off < MH_MAX_PARAMS; i++) hs.params[off++] = mt.params[i];
      hs.nparams = off;
      hs.ret = mh_strdup(mt.ret);
      int64_t h = mh_new_handle(&hs);
      MhState *st = mh_handle_state(h);
      st->op = is_static_req2 ? MH_OP_BUILTIN_STATIC : MH_OP_BUILTIN_VIRTUAL;
      st->owner = owner;
      st->name = mh_strdup(mname);
      st->mdesc = mh_strdup(mdesc);
      return h;
    }
    mh_throw("java/lang/NoSuchMethodException", mname);
  }
  if (iface_owner == NULL) {
    int is_static = (info.access & 0x0008) != 0;
    if (is_static_req && !is_static) mh_throw("java/lang/NoSuchMethodException", mname);
    if (is_virtual_req && is_static) mh_throw("java/lang/NoSuchMethodException", mname);
    jc_class *recv = NULL;
    if (kind == 7 && special_caller != 0) recv = (jc_class *)(intptr_t)special_caller;
    else if (kind == 5 || kind == 9) recv = owner;
    if (!mh_lookup_member_allowed(lk, info.declaring, info.access, recv))
      mh_throw("java/lang/IllegalAccessException", mname);
    if (is_static_req && info.fn == NULL)
      mh_throw("java/lang/NoSuchMethodException", mname);
    if (kind == 7 && info.fn == NULL)
      mh_throw("java/lang/NoSuchMethodException", mname);
  } else {
    /* Interface method with no compiled metadata: dispatch dynamically. */
    if (kind == 6 || kind == 7)
      mh_throw("java/lang/NoSuchMethodException", mname);
    if (!mh_lookup_class_allowed(lk, owner))
      mh_throw("java/lang/IllegalAccessException", mname);
  }
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int off = 0;
  if (is_virtual_req) {
    const char *recv_desc = mh_desc_of_class(kind == 7 && special_caller != 0
                                                ? (jc_class *)(intptr_t)special_caller
                                                : owner);
    hs.params[off++] = mh_strdup(recv_desc);
  }
  for (int i = 0; i < mt.nparams && off < MH_MAX_PARAMS; i++) hs.params[off++] = mt.params[i];
  hs.nparams = off;
  hs.ret = mh_strdup(mt.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = is_static_req ? MH_OP_STATIC
                         : (kind == 7 ? MH_OP_SPECIAL : (kind == 9 ? MH_OP_INTERFACE : MH_OP_VIRTUAL));
  if (kind == 5 && iface_owner == NULL && (info.access & 0x0002) != 0) {
    /* Private methods are bound non-virtually. */
    st->op = MH_OP_SPECIAL;
  }
  st->owner = owner;
  st->decl = iface_owner != NULL ? iface_owner : info.declaring;
  st->name = mh_strdup(mname);
  st->mdesc = mh_strdup(mdesc);
  st->fn = iface_owner != NULL ? NULL : info.fn;
  st->access = iface_owner != NULL ? 0 : info.access;
  return h;
}

int64_t jc_mh_lookup_find_static(int64_t lookup, int64_t cls, int64_t name, int64_t type) {
  return mh_lookup_find_method_common(lookup, cls, name, type, 6, 0);
}
int64_t jc_mh_lookup_find_virtual(int64_t lookup, int64_t cls, int64_t name, int64_t type) {
  return mh_lookup_find_method_common(lookup, cls, name, type, 5, 0);
}
int64_t jc_mh_lookup_find_ctor(int64_t lookup, int64_t cls, int64_t type) {
  char empty[1] = {0};
  (void)empty;
  return mh_lookup_find_method_common(lookup, cls, jc_string_from_utf8("<init>", 6), type, 8, 0);
}
int64_t jc_mh_lookup_find_special(int64_t lookup, int64_t cls, int64_t name, int64_t type,
                                  int64_t caller) {
  return mh_lookup_find_method_common(lookup, cls, name, type, 7, caller);
}

static int64_t mh_lookup_find_field_common_ex(int64_t lookup, int64_t cls, int64_t name,
                                              int64_t type, int is_static, int is_set,
                                              int allow_final) {
  if (cls == 0 || name == 0 || type == 0) jc_throw_null();
  MhLookup *lk = lookup != 0 ? mh_lookup_state(lookup) : NULL;
  jc_class *owner = (jc_class *)(intptr_t)cls;
  char *fname = mh_to_utf8(name);
  char *want = mh_desc_of_class((jc_class *)(intptr_t)type);
  jc_class *decl = NULL;
  int32_t fstatic = 0, off = 0, access = 0;
  int64_t addr = 0;
  const char *fdesc = NULL;
  if (!jc_reflect_field_lookup_decl(owner, fname, 1, &decl, &fstatic, &off, &addr,
                                    &fdesc, &access))
    mh_throw("java/lang/NoSuchFieldException", fname);
  if (fdesc == NULL || strcmp(fdesc, want) != 0)
    mh_throw("java/lang/NoSuchFieldException", fname);
  if ((fstatic != 0) != (is_static != 0))
    mh_throw("java/lang/NoSuchFieldException", fname);
  if (lk != NULL && !mh_lookup_member_allowed(lk, decl, access, is_static ? NULL : owner))
    mh_throw("java/lang/IllegalAccessException", fname);
  if (is_set && (access & 0x0010) != 0 && !allow_final)
    mh_throw("java/lang/IllegalAccessException", "unexpected set of a final field");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  if (is_static) {
    if (is_set) {
      hs.nparams = 1;
      hs.params[0] = mh_strdup(fdesc);
      hs.ret = mh_strdup("V");
    } else {
      hs.nparams = 0;
      hs.ret = mh_strdup(fdesc);
    }
  } else {
    if (is_set) {
      hs.nparams = 2;
      hs.params[0] = mh_desc_of_class(owner);
      hs.params[1] = mh_strdup(fdesc);
      hs.ret = mh_strdup("V");
    } else {
      hs.nparams = 1;
      hs.params[0] = mh_desc_of_class(owner);
      hs.ret = mh_strdup(fdesc);
    }
  }
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = is_static ? (is_set ? MH_OP_STATIC_FIELD_SET : MH_OP_STATIC_FIELD_GET)
                     : (is_set ? MH_OP_FIELD_SET : MH_OP_FIELD_GET);
  st->owner = owner;
  st->decl = decl;
  st->name = mh_strdup(fname);
  st->mdesc = mh_strdup(fdesc);
  st->field_offset = off;
  st->field_addr = addr;
  st->field_static = is_static;
  st->access = access;
  return h;
}

static int64_t mh_lookup_find_field_common(int64_t lookup, int64_t cls, int64_t name,
                                           int64_t type, int is_static, int is_set) {
  return mh_lookup_find_field_common_ex(lookup, cls, name, type, is_static, is_set, 0);
}

int64_t jc_mh_lookup_find_getter(int64_t lookup, int64_t cls, int64_t name, int64_t type) {
  return mh_lookup_find_field_common(lookup, cls, name, type, 0, 0);
}
int64_t jc_mh_lookup_find_setter(int64_t lookup, int64_t cls, int64_t name, int64_t type) {
  return mh_lookup_find_field_common(lookup, cls, name, type, 0, 1);
}
int64_t jc_mh_lookup_find_static_getter(int64_t lookup, int64_t cls, int64_t name, int64_t type) {
  return mh_lookup_find_field_common(lookup, cls, name, type, 1, 0);
}
int64_t jc_mh_lookup_find_static_setter(int64_t lookup, int64_t cls, int64_t name, int64_t type) {
  return mh_lookup_find_field_common(lookup, cls, name, type, 1, 1);
}

int64_t jc_mh_lookup_bind(int64_t lookup, int64_t obj, int64_t name, int64_t type) {
  if (obj == 0) jc_throw_null();
  jc_class *cls = jc_class_of(obj);
  int64_t mh = jc_mh_lookup_find_virtual(lookup, (int64_t)(intptr_t)cls, name, type);
  return jc_mh_bind_to(mh, obj);
}

int64_t jc_mh_link_const(int32_t kind, int64_t owner_cls, int64_t name, int64_t desc,
                         jc_class *caller) {
  if (owner_cls == 0 || name == 0 || desc == 0) jc_throw_null();
  jc_class *owner = (jc_class *)(intptr_t)owner_cls;
  char *ds = mh_to_utf8(desc);
  int64_t lk = mh_new_lookup_obj(caller, NULL, MH_MODE_FULL);
  if (kind >= 1 && kind <= 4) {
    jc_class *ft = mh_class_of_desc(ds);
    if (ft == NULL) mh_throw("java/lang/NoSuchFieldException", mh_to_utf8(name));
    int64_t ftv = (int64_t)(intptr_t)ft;
    if (kind == 1) return jc_mh_lookup_find_getter(lk, owner_cls, name, ftv);
    if (kind == 2) return jc_mh_lookup_find_static_getter(lk, owner_cls, name, ftv);
    if (kind == 3) return jc_mh_lookup_find_setter(lk, owner_cls, name, ftv);
    return jc_mh_lookup_find_static_setter(lk, owner_cls, name, ftv);
  }
  int64_t type_obj = mh_make_type_obj(ds);
  switch (kind) {
    case 5: return jc_mh_lookup_find_virtual(lk, owner_cls, name, type_obj);
    case 6: return jc_mh_lookup_find_static(lk, owner_cls, name, type_obj);
    case 7:
      return jc_mh_lookup_find_special(lk, owner_cls, name, type_obj,
                                       (int64_t)(intptr_t)caller);
    case 8: return jc_mh_lookup_find_ctor(lk, owner_cls, type_obj);
    case 9: return jc_mh_lookup_find_virtual(lk, owner_cls, name, type_obj);
  }
  mh_throw("java/lang/LinkageError", "bad method handle reference kind");
  return 0;
}

/* ---------------------------------------------------------- handle creation */

int64_t jc_mh_array_getter(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *ak = (jc_class *)(intptr_t)array_cls;
  if (ak->kind != JC_KIND_ARRAY)
    mh_illegal_arg("not an array class");
  char *adesc = mh_desc_of_class(ak);
  char *comp = mh_array_component_desc(adesc);
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 2;
  hs.params[0] = adesc;
  hs.params[1] = mh_strdup("I");
  hs.ret = comp;
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_ARRAY_GET;
  st->owner = ak;
  st->array_desc = mh_strdup(adesc);
  st->elem_desc = mh_strdup(comp);
  return h;
}

int64_t jc_mh_array_setter(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *ak = (jc_class *)(intptr_t)array_cls;
  if (ak->kind != JC_KIND_ARRAY) mh_illegal_arg("not an array class");
  char *adesc = mh_desc_of_class(ak);
  char *comp = mh_array_component_desc(adesc);
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 3;
  hs.params[0] = adesc;
  hs.params[1] = mh_strdup("I");
  hs.params[2] = comp;
  hs.ret = mh_strdup("V");
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_ARRAY_SET;
  st->owner = ak;
  st->array_desc = mh_strdup(adesc);
  st->elem_desc = mh_strdup(comp);
  return h;
}

int64_t jc_mh_array_length(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *ak = (jc_class *)(intptr_t)array_cls;
  if (ak->kind != JC_KIND_ARRAY) mh_illegal_arg("not an array class");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 1;
  hs.params[0] = mh_desc_of_class(ak);
  hs.ret = mh_strdup("I");
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_ARRAY_LENGTH;
  st->owner = ak;
  st->array_desc = mh_desc_of_class(ak);
  return h;
}

int64_t jc_mh_array_constructor(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *ak = (jc_class *)(intptr_t)array_cls;
  if (ak->kind != JC_KIND_ARRAY) mh_illegal_arg("not an array class");
  char *adesc = mh_desc_of_class(ak);
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 1;
  hs.params[0] = mh_strdup("I");
  hs.ret = mh_strdup(adesc);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_ARRAY_NEW;
  st->owner = ak;
  st->array_desc = mh_strdup(adesc);
  return h;
}

int64_t jc_mh_constant(int64_t cls, int64_t value) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  char *td = mh_desc_of_class(k);
  if (strcmp(td, "V") == 0) mh_illegal_arg("void type");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 0;
  hs.ret = mh_strdup(td);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_CONSTANT;
  if (mh_is_ref_desc(td)) {
    if (value != 0 && strcmp(td, "Ljava/lang/Object;") != 0) {
      jc_class *target = mh_class_of_desc(td);
      if (target != NULL && !jc_instanceof(value, target)) jc_throw_classcast();
    }
    st->value = value;
  } else {
    if (value == 0) jc_throw_null();
    jc_class *ok = jc_class_of(value);
    char from = mh_wrapper_kind(ok);
    if (from != td[0]) jc_throw_classcast();
    st->value = mh_convert_prim(from, td[0], jc_unbox(value));
  }
  return h;
}

int64_t jc_mh_identity(int64_t cls) {
  if (cls == 0) jc_throw_null();
  char *td = mh_desc_of_class((jc_class *)(intptr_t)cls);
  if (strcmp(td, "V") == 0) mh_illegal_arg("parameter type cannot be void");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 1;
  hs.params[0] = mh_strdup(td);
  hs.ret = mh_strdup(td);
  int64_t h = mh_new_handle(&hs);
  mh_handle_state(h)->op = MH_OP_IDENTITY;
  return h;
}

int64_t jc_mh_zero(int64_t cls) {
  if (cls == 0) jc_throw_null();
  char *td = mh_desc_of_class((jc_class *)(intptr_t)cls);
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = 0;
  hs.ret = mh_strdup(td);
  int64_t h = mh_new_handle(&hs);
  mh_handle_state(h)->op = MH_OP_ZERO;
  return h;
}

int64_t jc_mh_empty(int64_t type) {
  const char *desc = mh_type_obj_desc(type);
  MhSig hs;
  if (!mh_parse_sig_desc(desc, &hs)) mh_wrong_type("bad MethodType");
  int64_t h = mh_new_handle(&hs);
  mh_handle_state(h)->op = MH_OP_ZERO_ARGS;
  return h;
}

int64_t jc_mh_insert_arguments(int64_t target, int32_t pos, int64_t args) {
  MhState *tst = mh_handle_state(target);
  if (args == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)args;
  int n = a->length;
  if (pos < 0 || pos + n > tst->sig.nparams)
    mh_illegal_arg("insertArguments position out of range");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < pos; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  for (int i = pos + n; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_INSERT;
  st->target = target;
  st->pos = pos;
  st->aux = n;
  if (n > 0) {
    st->inserted = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
    for (int i = 0; i < n; i++) {
      int64_t obj = *(int64_t *)(a->data + (size_t)i * 8);
      st->inserted[i] = mh_obj_to_raw(obj, tst->sig.params[pos + i]);
    }
  }
  return h;
}

int64_t jc_mh_feather_arguments(int64_t target, int32_t pos, int64_t filters) {
  MhState *tst = mh_handle_state(target);
  if (filters == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)filters;
  int nf = a->length;
  if (pos < 0 || pos + nf > tst->sig.nparams)
    mh_illegal_arg("filterArguments position out of range");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < pos; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  for (int i = 0; i < nf; i++) {
    int64_t fh = *(int64_t *)(a->data + (size_t)i * 8);
    if (fh == 0) {
      hs.params[out++] = mh_strdup(tst->sig.params[pos + i]);
    } else {
      MhState *fst = mh_handle_state(fh);
      if (fst->sig.nparams != 1)
        mh_illegal_arg("filter must accept one argument");
      if (!mh_desc_equal(fst->sig.ret, tst->sig.params[pos + i]))
        mh_illegal_arg("filter return type does not match target parameter");
      if (out >= MH_MAX_PARAMS) mh_illegal_arg("too many parameters");
      hs.params[out++] = mh_strdup(fst->sig.params[0]);
    }
  }
  for (int i = pos + nf; i < tst->sig.nparams; i++)
    hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_FILTER;
  st->target = target;
  st->pos = pos;
  st->nfilters = nf;
  st->filters = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(nf > 0 ? nf : 1));
  for (int i = 0; i < nf; i++) st->filters[i] = *(int64_t *)(a->data + (size_t)i * 8);
  return h;
}

int64_t jc_mh_collect_arguments(int64_t target, int32_t pos, int64_t collector) {
  MhState *tst = mh_handle_state(target);
  MhState *cst = mh_handle_state(collector);
  int void_collector = mh_desc_equal(cst->sig.ret, "V");
  if (void_collector) {
    if (pos < 0 || pos > tst->sig.nparams)
      mh_illegal_arg("collectArguments position out of range");
  } else {
    if (pos < 0 || pos >= tst->sig.nparams)
      mh_illegal_arg("collectArguments position out of range");
    if (!mh_desc_equal(tst->sig.params[pos], cst->sig.ret))
      mh_illegal_arg("collector return type does not match target parameter");
  }
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < pos; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  for (int i = 0; i < cst->sig.nparams; i++) hs.params[out++] = mh_strdup(cst->sig.params[i]);
  if (void_collector) {
    for (int i = pos; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  } else {
    for (int i = pos + 1; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  }
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_COLLECT;
  st->target = target;
  st->target2 = collector;
  st->pos = pos;
  st->aux2 = void_collector;
  return h;
}

int64_t jc_mh_fold_arguments(int64_t target, int32_t pos, int64_t combiner) {
  MhState *tst = mh_handle_state(target);
  MhState *cst = mh_handle_state(combiner);
  int void_combiner = mh_desc_equal(cst->sig.ret, "V");
  int fold_vals = void_combiner ? 0 : 1;
  int after = pos + fold_vals;
  if (pos < 0 || pos > tst->sig.nparams) mh_illegal_arg("foldArguments position out of range");
  if (after + cst->sig.nparams > tst->sig.nparams)
    mh_illegal_arg("combiner consumes more arguments than available");
  if (!void_combiner && !mh_desc_equal(tst->sig.params[pos], cst->sig.ret))
    mh_illegal_arg("combiner return type does not match target parameter");
  for (int i = 0; i < cst->sig.nparams; i++)
    if (!mh_desc_equal(tst->sig.params[after + i], cst->sig.params[i]))
      mh_illegal_arg("combiner parameter types do not match folded arguments");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < tst->sig.nparams; i++) {
    if (!void_combiner && i == pos) continue;
    hs.params[out++] = mh_strdup(tst->sig.params[i]);
  }
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_FOLD;
  st->target = target;
  st->target2 = combiner;
  st->pos = pos;
  st->aux2 = void_combiner;
  return h;
}

int64_t jc_mh_fold_arguments_default(int64_t target, int64_t combiner) {
  return jc_mh_fold_arguments(target, 0, combiner);
}

int64_t jc_mh_guard_with_test(int64_t test, int64_t target, int64_t fallback) {
  MhState *tst = mh_handle_state(target);
  MhState *fst = mh_handle_state(fallback);
  MhState *testst = mh_handle_state(test);
  if (tst->sig.nparams != fst->sig.nparams ||
      !mh_desc_equal(tst->sig.ret, fst->sig.ret))
    mh_illegal_arg("guard target and fallback types differ");
  if (!mh_desc_equal(testst->sig.ret, "Z"))
    mh_illegal_arg("guard test must return boolean");
  if (testst->sig.nparams > tst->sig.nparams)
    mh_illegal_arg("guard test has too many parameters");
  for (int i = 0; i < testst->sig.nparams; i++)
    if (!mh_desc_equal(testst->sig.params[i], tst->sig.params[i]))
      mh_illegal_arg("guard test parameter types differ");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = tst->sig.nparams;
  for (int i = 0; i < tst->sig.nparams; i++) hs.params[i] = mh_strdup(tst->sig.params[i]);
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_GUARD;
  st->target = target;
  st->target2 = fallback;
  st->target3 = test;
  return h;
}

int64_t jc_mh_filter_return_value(int64_t target, int64_t filter) {
  MhState *tst = mh_handle_state(target);
  MhState *fst = mh_handle_state(filter);
  int target_void = mh_desc_equal(tst->sig.ret, "V");
  if (target_void) {
    if (fst->sig.nparams != 0)
      mh_illegal_arg("filterReturnValue filter for void target must take no arguments");
  } else {
    if (fst->sig.nparams != 1 || !mh_desc_equal(tst->sig.ret, fst->sig.params[0]))
      mh_illegal_arg("filterReturnValue type mismatch");
  }
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(fst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_FILTER_RETURN;
  st->target = target;
  st->target2 = filter;
  return h;
}

int64_t jc_mh_drop_arguments(int64_t target, int32_t pos, int64_t types) {
  MhState *tst = mh_handle_state(target);
  if (types == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)types;
  int n = a->length;
  if (pos < 0 || pos > tst->sig.nparams) mh_illegal_arg("dropArguments position out of range");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < pos; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  for (int i = 0; i < n; i++) {
    int64_t cls = *(int64_t *)(a->data + (size_t)i * 8);
    hs.params[out++] = mh_desc_of_class((jc_class *)(intptr_t)cls);
  }
  for (int i = pos; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_DROP;
  st->target = target;
  st->pos = pos;
  st->aux = n;
  return h;
}

int64_t jc_mh_drop_arguments_list(int64_t target, int32_t pos, int64_t list) {
  if (list == 0) jc_throw_null();
  jc_class *list_cls = jc_class_of(list);
  jc_class *iface = jc_class_for_name("java/util/List");
  void *size_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "size", "()I") : NULL;
  void *get_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "get", "(I)Ljava/lang/Object;") : NULL;
  int32_t n = size_fn ? (int32_t)mh_call_fn(size_fn, &list, 1) : jc_list_size(list);
  if (n < 0) n = 0;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  for (int32_t i = 0; i < n; i++) {
    int64_t cls = get_fn ? mh_call_fn(get_fn, (int64_t[]){list, i}, 2) : jc_list_get(list, i);
    *(int64_t *)(a->data + (size_t)i * 8) = cls;
  }
  return jc_mh_drop_arguments(target, pos, (int64_t)(intptr_t)a);
}

static int64_t mh_make_as_type(int64_t mh, int64_t type, int explicit);

int64_t jc_mh_explicit_cast(int64_t target, int64_t type) {
  return mh_make_as_type(target, type, 1);
}

int64_t jc_mh_spread_invoker(int64_t type, int32_t leading) {
  const char *tdesc = mh_type_obj_desc(type);
  MhSig ts;
  if (!mh_parse_sig_desc(tdesc, &ts)) mh_wrong_type("bad invoker type");
  if (leading < 0 || leading > ts.nparams)
    mh_illegal_arg("leadingArgCount out of range");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  hs.params[out++] = mh_strdup("Ljava/lang/invoke/MethodHandle;");
  for (int i = 0; i < leading; i++) hs.params[out++] = mh_strdup(ts.params[i]);
  hs.params[out++] = mh_strdup("[Ljava/lang/Object;");
  hs.nparams = out;
  hs.ret = mh_strdup(ts.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_SPREAD_INVOKER;
  st->aux = leading;
  st->invoker_desc = mh_strdup(tdesc);
  return h;
}

static int64_t mh_make_invoker(int64_t type, int exact) {
  const char *tdesc = mh_type_obj_desc(type);
  MhSig ts;
  if (!mh_parse_sig_desc(tdesc, &ts)) mh_wrong_type("bad invoker type");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  hs.params[out++] = mh_strdup("Ljava/lang/invoke/MethodHandle;");
  for (int i = 0; i < ts.nparams; i++) hs.params[out++] = mh_strdup(ts.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(ts.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_INVOKER;
  st->aux2 = exact;
  st->invoker_desc = mh_strdup(tdesc);
  return h;
}

int64_t jc_mh_exact_invoker(int64_t type) { return mh_make_invoker(type, 1); }
int64_t jc_mh_invoker(int64_t type) { return mh_make_invoker(type, 0); }

/* ----------------------------------------------------------- MethodHandle */

int64_t jc_mh_type(int64_t mh) { return mh_handle_type_obj(mh); }

char *jc_mh_type_desc_c(int64_t mh) {
  if (mh == 0) return NULL;
  MhState *st = mh_handle_state(mh);
  return mh_sig_desc_of(&st->sig);
}

int64_t jc_mh_new_foreign_downcall(void *fn, const char *desc, int64_t state) {
  MhSig sig;
  if (desc == NULL || !mh_parse_sig_desc(desc, &sig))
    mh_wrong_type("bad foreign function descriptor");
  int64_t h = mh_new_handle(&sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_FOREIGN_DOWN;
  st->fn = fn;
  st->value = state;
  return h;
}

int64_t jc_mh_new_dynalink(int64_t state, const char *desc) {
  MhSig sig;
  if (desc == NULL || !mh_parse_sig_desc(desc, &sig))
    mh_wrong_type("bad dynalink call site descriptor");
  int64_t h = mh_new_handle(&sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_DYNALINK;
  st->value = state;
  return h;
}

int64_t jc_mh_invoke_raw_desc(int64_t mh, const char *desc,
                              const int64_t *args, int32_t nargs) {
  if (mh == 0) jc_throw_null();
  if (desc == NULL) mh_wrong_type("missing descriptor");
  MhSig csig;
  if (!mh_parse_sig_desc(desc, &csig)) mh_wrong_type("bad descriptor");
  if (nargs != csig.nparams) mh_wrong_type("wrong argument count");
  return mh_invoke_with_desc(mh, desc, (int64_t *)args, nargs, 0);
}

static int64_t mh_make_as_type(int64_t mh, int64_t type, int explicit) {
  if (type == 0) jc_throw_null();
  MhState *tst = mh_handle_state(mh);
  MhSig ns;
  if (!mh_parse_sig_desc(mh_type_obj_desc(type), &ns)) mh_wrong_type("bad target MethodType");
  char *old_desc = mh_sig_desc_of(&tst->sig);
  const char *new_desc = mh_type_obj_desc(type);
  if (mh_desc_equal(old_desc, new_desc)) return mh;
  if (tst->sig.nparams != ns.nparams)
    mh_wrong_type("wrong number of parameters for asType");
  if (!mh_can_convert_desc(tst->sig.ret, ns.ret, explicit))
    mh_wrong_type("return type cannot be converted by asType");
  for (int32_t i = 0; i < ns.nparams; i++) {
    if (!mh_can_convert_desc(ns.params[i], tst->sig.params[i], explicit))
      mh_wrong_type("parameter type cannot be converted by asType");
  }
  int64_t h = mh_new_handle(&ns);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_ASTYPE;
  st->target = mh;
  st->explicit_cast = explicit;
  return h;
}

int64_t jc_mh_as_type(int64_t mh, int64_t type) {
  return mh_make_as_type(mh, type, 0);
}

static char *mh_array_type_desc(int64_t array_cls) {
  if (array_cls == 0) jc_throw_null();
  jc_class *ak = (jc_class *)(intptr_t)array_cls;
  if (ak->kind != JC_KIND_ARRAY) mh_illegal_arg("not an array class");
  return mh_desc_of_class(ak);
}

static int64_t mh_make_spreader(int64_t mh, int32_t pos, int64_t array_cls, int32_t len) {
  MhState *tst = mh_handle_state(mh);
  char *adesc = mh_array_type_desc(array_cls);
  char *comp = mh_array_component_desc(adesc);
  if (pos < 0 || pos > tst->sig.nparams) mh_illegal_arg("asSpreader position out of range");
  if (len < 0) len = tst->sig.nparams - pos;
  if (pos + len > tst->sig.nparams || pos + len > MH_MAX_PARAMS)
    mh_illegal_arg("asSpreader length out of range");
  for (int i = 0; i < len; i++) {
    if (!mh_desc_equal(tst->sig.params[pos + i], comp))
      mh_illegal_arg("array type not assignable to arguments");
  }
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < pos; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.params[out++] = mh_strdup(adesc);
  for (int i = pos + len; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_SPREAD;
  st->target = mh;
  st->pos = pos;
  st->aux = len;
  st->array_desc = mh_strdup(adesc);
  st->elem_desc = mh_strdup(comp);
  return h;
}

int64_t jc_mh_as_spreader(int64_t mh, int64_t array_cls, int32_t len) {
  MhState *tst = mh_handle_state(mh);
  return mh_make_spreader(mh, tst->sig.nparams - len, array_cls, len);
}

int64_t jc_mh_as_spreader_pos(int64_t mh, int32_t pos, int64_t array_cls, int32_t len) {
  return mh_make_spreader(mh, pos, array_cls, len);
}

static int64_t mh_make_collector(int64_t mh, int32_t pos, int64_t array_cls, int32_t len) {
  MhState *tst = mh_handle_state(mh);
  char *adesc = mh_array_type_desc(array_cls);
  char *comp = mh_array_component_desc(adesc);
  if (pos < 0 || pos >= tst->sig.nparams) mh_illegal_arg("asCollector position out of range");
  if (!mh_desc_equal(tst->sig.params[pos], adesc))
    mh_illegal_arg("array type not assignable to argument");
  if (len < 0 || pos + len > MH_MAX_PARAMS)
    mh_illegal_arg("asCollector length out of range");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  int out = 0;
  for (int i = 0; i < pos; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  for (int i = 0; i < len; i++) hs.params[out++] = mh_strdup(comp);
  for (int i = pos + 1; i < tst->sig.nparams; i++) hs.params[out++] = mh_strdup(tst->sig.params[i]);
  hs.nparams = out;
  hs.ret = mh_strdup(tst->sig.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_COLLECT_ARRAY;
  st->target = mh;
  st->pos = pos;
  st->aux = len;
  st->array_desc = mh_strdup(adesc);
  st->elem_desc = mh_strdup(comp);
  return h;
}

int64_t jc_mh_as_collector(int64_t mh, int64_t array_cls, int32_t len) {
  MhState *tst = mh_handle_state(mh);
  return mh_make_collector(mh, tst->sig.nparams - 1, array_cls, len);
}

int64_t jc_mh_as_collector_pos(int64_t mh, int32_t pos, int64_t array_cls, int32_t len) {
  return mh_make_collector(mh, pos, array_cls, len);
}

int64_t jc_mh_as_varargs_collector(int64_t mh, int64_t array_cls) {
  MhState *tst = mh_handle_state(mh);
  char *adesc = mh_array_type_desc(array_cls);
  if (tst->sig.nparams < 1)
    mh_illegal_arg("target has no trailing array parameter");
  if (!mh_desc_equal(tst->sig.params[tst->sig.nparams - 1], adesc))
    mh_illegal_arg("target trailing parameter is not the array type");
  MhSig hs = tst->sig;
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_VARARGS;
  st->target = mh;
  st->pos = tst->sig.nparams - 1;
  st->array_desc = mh_strdup(adesc);
  st->elem_desc = mh_array_component_desc(adesc);
  return h;
}

int64_t jc_mh_is_varargs_collector(int64_t mh) {
  return mh_handle_state(mh)->op == MH_OP_VARARGS;
}

int64_t jc_mh_as_fixed_arity(int64_t mh) {
  MhState *st = mh_handle_state(mh);
  if (st->op == MH_OP_VARARGS) return st->target;
  return mh;
}

int64_t jc_mh_bind_to(int64_t mh, int64_t arg) {
  MhState *tst = mh_handle_state(mh);
  if (tst->sig.nparams < 1) mh_illegal_arg("handle has no leading parameter");
  /* Use insertArguments with a one-element Object[] containing arg. */
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, 1, 8);
  *(int64_t *)(a->data) = arg;
  return jc_mh_insert_arguments(mh, 0, (int64_t)(intptr_t)a);
}


/* ------------------------------------------------- new adapters and info */

static int64_t mh_make_handle_descs(const char *const *params, int nparams,
                                    const char *ret, int op) {
  if (nparams > MH_MAX_PARAMS) mh_illegal_arg("too many parameters");
  MhSig sig;
  memset(&sig, 0, sizeof sig);
  sig.nparams = nparams;
  for (int i = 0; i < nparams; i++) sig.params[i] = mh_strdup(params[i]);
  sig.ret = mh_strdup(ret);
  int64_t h = mh_new_handle(&sig);
  mh_handle_state(h)->op = op;
  return h;
}

static int64_t mh_make_class_desc_array(const char **descs, int n) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  for (int i = 0; i < n; i++) {
    jc_class *k = mh_class_of_desc(descs[i]);
    *(int64_t *)(a->data + (size_t)i * 8) = (int64_t)(intptr_t)k;
  }
  return (int64_t)(intptr_t)a;
}

static int64_t mh_drop_to_match_descs(int64_t target, int32_t skip,
                                      const char **newt, int nnew, int32_t pos) {
  MhState *tst = mh_handle_state(target);
  if (skip < 0 || skip > tst->sig.nparams) mh_illegal_arg("illegal skip");
  if (pos < 0 || pos > nnew) mh_illegal_arg("illegal pos");
  int match = tst->sig.nparams - skip;
  const char **old = (const char **)&tst->sig.params[skip];
  const char **addp = &newt[pos];
  int add = nnew - pos;
  if (match > add) mh_illegal_arg("argument lists do not match");
  for (int i = 0; i < match; i++)
    if (!mh_desc_equal(old[i], addp[i]))
      mh_illegal_arg("argument lists do not match");
  int tail = add - match;
  int64_t adapter = target;
  if (tail > 0) {
    int64_t arr = mh_make_class_desc_array(&addp[match], tail);
    adapter = jc_mh_drop_arguments(adapter, skip + match, arr);
  }
  if (pos > 0) {
    int64_t arr = mh_make_class_desc_array(newt, pos);
    adapter = jc_mh_drop_arguments(adapter, skip, arr);
  }
  return adapter;
}

static int64_t mh_pad_handle_to(int64_t target, const char **params, int nparams) {
  MhState *tst = mh_handle_state(target);
  if (tst->sig.nparams > nparams) mh_illegal_arg("handle has too many parameters");
  for (int i = 0; i < tst->sig.nparams; i++)
    if (!mh_desc_equal(tst->sig.params[i], params[i]))
      mh_illegal_arg("handle parameter types do not match loop types");
  if (tst->sig.nparams == nparams) return target;
  int extra = nparams - tst->sig.nparams;
  int64_t arr = mh_make_class_desc_array(&params[tst->sig.nparams], extra);
  return jc_mh_drop_arguments(target, tst->sig.nparams, arr);
}

int64_t jc_mh_drop_arguments_to_match(int64_t target, int32_t skip, int64_t types, int32_t pos) {
  if (target == 0 || types == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)types;
  int n = a->length;
  const char **descs = (const char **)GC_MALLOC(sizeof(char *) * (size_t)(n > 0 ? n : 1));
  for (int i = 0; i < n; i++) {
    int64_t cls = *(int64_t *)(a->data + (size_t)i * 8);
    if (cls == 0) jc_throw_null();
    char *d = mh_desc_of_class((jc_class *)(intptr_t)cls);
    if (d == NULL || mh_is_void_desc(d)) mh_illegal_arg("void type in dropArgumentsToMatch");
    descs[i] = d;
  }
  return mh_drop_to_match_descs(target, skip, descs, n, pos);
}

int64_t jc_mh_drop_arguments_to_match_list(int64_t target, int32_t skip, int64_t list, int32_t pos) {
  if (target == 0 || list == 0) jc_throw_null();
  jc_class *list_cls = jc_class_of(list);
  jc_class *iface = jc_class_for_name("java/util/List");
  void *size_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "size", "()I") : NULL;
  void *get_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "get", "(I)Ljava/lang/Object;") : NULL;
  int32_t n = size_fn ? (int32_t)mh_call_fn(size_fn, &list, 1) : jc_list_size(list);
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  for (int32_t i = 0; i < n; i++) {
    int64_t cls = get_fn ? mh_call_fn(get_fn, (int64_t[]){list, i}, 2) : jc_list_get(list, i);
    *(int64_t *)(a->data + (size_t)i * 8) = cls;
  }
  return jc_mh_drop_arguments_to_match(target, skip, (int64_t)(intptr_t)a, pos);
}

int64_t jc_mh_permute_arguments(int64_t target, int64_t type, int64_t reorder) {
  if (target == 0 || type == 0 || reorder == 0) jc_throw_null();
  MhState *tst = mh_handle_state(target);
  MhSig ns;
  const char *nd = mh_type_obj_desc(type);
  if (!mh_parse_sig_desc(nd, &ns)) mh_wrong_type("bad MethodType");
  if (!mh_desc_equal(tst->sig.ret, ns.ret))
    mh_illegal_arg("permuteArguments return type mismatch");
  jc_array *a = (jc_array *)(intptr_t)reorder;
  int nr = a->length;
  if (nr != tst->sig.nparams)
    mh_illegal_arg("permuteArguments reorder length mismatch");
  int32_t *ord = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(nr > 0 ? nr : 1));
  for (int i = 0; i < nr; i++) {
    int32_t idx = (int32_t)*(int64_t *)(a->data + (size_t)i * 8);
    if (idx < 0 || idx >= ns.nparams)
      mh_illegal_arg("permuteArguments index out of range");
    if (!mh_desc_equal(tst->sig.params[i], ns.params[idx]))
      mh_illegal_arg("permuteArguments parameter type mismatch");
    ord[i] = idx;
  }
  int64_t h = mh_new_handle(&ns);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_PERMUTE;
  st->target = target;
  st->reorder = ord;
  st->nreorder = nr;
  return h;
}

static int64_t mh_call_ctx(void *p) {
  MhCallCtx *c = (MhCallCtx *)p;
  return mh_invoke_raw(c->target, c->args, c->nargs);
}

int64_t jc_mh_catch_exception(int64_t target, int64_t ex_type, int64_t handler) {
  if (target == 0 || ex_type == 0 || handler == 0) jc_throw_null();
  MhState *tst = mh_handle_state(target);
  MhState *hst = mh_handle_state(handler);
  jc_class *ex = (jc_class *)(intptr_t)ex_type;
  jc_class *thr = jc_class_for_name("java/lang/Throwable");
  if (thr == NULL || !mh_class_assignable_from(ex, thr))
    mh_throw("java/lang/ClassCastException", ex->name ? ex->name : "not Throwable");
  if (hst->sig.nparams < 1)
    mh_illegal_arg("handler must accept exception");
  jc_class *hp0 = mh_class_of_desc(hst->sig.params[0]);
  if (!mh_class_assignable_from(ex, hp0))
    mh_illegal_arg("handler does not accept exception type");
  if (!mh_desc_equal(hst->sig.ret, tst->sig.ret))
    mh_illegal_arg("catch handler return type mismatch");
  if (hst->sig.nparams - 1 > tst->sig.nparams)
    mh_illegal_arg("handler has too many parameters");
  for (int i = 0; i < hst->sig.nparams - 1; i++)
    if (!mh_desc_equal(hst->sig.params[i + 1], tst->sig.params[i]))
      mh_illegal_arg("handler parameter types do not match target");
  int64_t h = mh_new_handle(&tst->sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_CATCH;
  st->target = target;
  st->target2 = handler;
  st->owner = ex;
  return h;
}

int64_t jc_mh_throw_exception(int64_t return_type, int64_t ex_type) {
  if (return_type == 0 || ex_type == 0) jc_throw_null();
  jc_class *ex = (jc_class *)(intptr_t)ex_type;
  jc_class *thr = jc_class_for_name("java/lang/Throwable");
  if (thr == NULL || !mh_class_assignable_from(ex, thr))
    mh_throw("java/lang/ClassCastException", ex->name ? ex->name : "not Throwable");
  const char *p[1] = { mh_desc_of_class(ex) };
  const char *r = mh_desc_of_class((jc_class *)(intptr_t)return_type);
  int64_t h = mh_make_handle_descs(p, 1, r, MH_OP_THROW);
  return h;
}

int64_t jc_mh_drop_return(int64_t target) {
  MhState *tst = mh_handle_state(target);
  if (mh_desc_equal(tst->sig.ret, "V")) return target;
  MhSig sig = tst->sig;
  sig.ret = mh_strdup("V");
  int64_t h = mh_new_handle(&sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_DROP_RETURN;
  st->target = target;
  return h;
}

int64_t jc_mh_table_switch(int64_t fallback, int64_t targets) {
  if (fallback == 0 || targets == 0) jc_throw_null();
  MhState *fst = mh_handle_state(fallback);
  if (fst->sig.nparams < 1 || !mh_desc_equal(fst->sig.params[0], "I"))
    mh_illegal_arg("tableSwitch fallback must accept leading int");
  jc_array *a = (jc_array *)(intptr_t)targets;
  int n = a->length;
  if (n <= 0) mh_illegal_arg("tableSwitch requires at least one target");
  int64_t *hs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int i = 0; i < n; i++) {
    int64_t th = *(int64_t *)(a->data + (size_t)i * 8);
    if (th == 0) jc_throw_null();
    MhState *tst = mh_handle_state(th);
    char *td = mh_sig_desc_of(&tst->sig);
    char *fd = mh_sig_desc_of(&fst->sig);
    if (!mh_desc_equal(td, fd))
      mh_illegal_arg("tableSwitch targets must have same type as fallback");
    hs[i] = th;
  }
  int64_t h = mh_new_handle(&fst->sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_TABLE_SWITCH;
  st->target = fallback;
  st->handles = hs;
  st->nhandles = n;
  return h;
}

static char *mh_void_desc(void) { return mh_strdup("V"); }

static int64_t mh_build_loop(int nclauses, int64_t *in, int64_t *step, int64_t *pred, int64_t *fini) {
  if (nclauses <= 0) mh_illegal_arg("no loop clauses");
  char *vt[16];
  int32_t var_index[16];
  char *vars[16];
  int nvars = 0;
  for (int i = 0; i < nclauses; i++) {
    MhState *ist = in[i] != 0 ? mh_handle_state(in[i]) : NULL;
    MhState *sst = step[i] != 0 ? mh_handle_state(step[i]) : NULL;
    if (ist != NULL && sst != NULL) {
      if (!mh_desc_equal(ist->sig.ret, sst->sig.ret))
        mh_illegal_arg("loop clause init and step return types differ");
      vt[i] = ist->sig.ret;
    } else if (ist != NULL) vt[i] = ist->sig.ret;
    else if (sst != NULL) vt[i] = sst->sig.ret;
    else vt[i] = mh_void_desc();
    if (!mh_desc_equal(vt[i], "V")) {
      if (nvars >= MH_MAX_PARAMS) mh_illegal_arg("too many loop variables");
      var_index[i] = nvars;
      vars[nvars++] = vt[i];
    } else {
      var_index[i] = -1;
    }
  }
  char *suffix[16];
  int nsuffix = 0;
  for (int i = 0; i < nclauses; i++) {
    int64_t hs[3] = { step[i], pred[i], fini[i] };
    for (int k = 0; k < 3; k++) {
      if (hs[k] == 0) continue;
      MhState *ms = mh_handle_state(hs[k]);
      if (ms->sig.nparams <= nvars) continue;
      int len = ms->sig.nparams - nvars;
      if (len > nsuffix) {
        nsuffix = len;
        for (int j = 0; j < len; j++) suffix[j] = ms->sig.params[nvars + j];
      }
    }
  }
  char *initBest[16];
  int ninitBest = 0;
  for (int i = 0; i < nclauses; i++) {
    if (in[i] == 0) continue;
    MhState *ms = mh_handle_state(in[i]);
    if (ms->sig.nparams > ninitBest) {
      ninitBest = ms->sig.nparams;
      for (int j = 0; j < ninitBest; j++) initBest[j] = ms->sig.params[j];
    }
  }
  if (ninitBest > nsuffix) {
    nsuffix = ninitBest;
    for (int j = 0; j < nsuffix; j++) suffix[j] = initBest[j];
  }
  for (int i = 0; i < nclauses; i++) {
    if (in[i] == 0) continue;
    MhState *ms = mh_handle_state(in[i]);
    if (ms->sig.nparams > nsuffix) mh_illegal_arg("loop init parameter types differ");
    for (int j = 0; j < ms->sig.nparams; j++)
      if (!mh_desc_equal(ms->sig.params[j], suffix[j]))
        mh_illegal_arg("loop init parameter types differ");
  }
  char *loopret = NULL;
  int nfini = 0;
  int nnonpred = 0;
  for (int i = 0; i < nclauses; i++) {
    if (pred[i] != 0) {
      MhState *ps = mh_handle_state(pred[i]);
      if (!mh_desc_equal(ps->sig.ret, "Z"))
        mh_illegal_arg("loop predicate must return boolean");
      nnonpred++;
    }
    if (fini[i] != 0) {
      MhState *fs = mh_handle_state(fini[i]);
      if (loopret == NULL) loopret = fs->sig.ret;
      else if (!mh_desc_equal(loopret, fs->sig.ret))
        mh_illegal_arg("loop finalizer return types differ");
      nfini++;
    }
  }
  if (nnonpred == 0) mh_illegal_arg("loop has no predicate");
  if (loopret == NULL) loopret = mh_void_desc();
  char *common[32];
  int ncommon = 0;
  for (int i = 0; i < nvars; i++) common[ncommon++] = vars[i];
  for (int i = 0; i < nsuffix; i++) {
    if (ncommon >= MH_MAX_PARAMS) mh_illegal_arg("loop has too many parameters");
    common[ncommon++] = suffix[i];
  }
  for (int i = 0; i < nclauses; i++) {
    int64_t hs[3] = { step[i], pred[i], fini[i] };
    for (int k = 0; k < 3; k++) {
      if (hs[k] == 0) continue;
      MhState *ms = mh_handle_state(hs[k]);
      if (ms->sig.nparams > ncommon)
        mh_illegal_arg("loop clause parameter types differ");
      for (int j = 0; j < ms->sig.nparams; j++)
        if (!mh_desc_equal(ms->sig.params[j], common[j]))
          mh_illegal_arg("loop clause parameter types differ");
    }
  }
  int64_t *ni = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nclauses);
  int64_t *ns = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nclauses);
  int64_t *np = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nclauses);
  int64_t *nf = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nclauses);
  for (int i = 0; i < nclauses; i++) {
    if (in[i] == 0) {
      int64_t h = mh_make_handle_descs((const char *const *)suffix, nsuffix,
                                       vt[i], MH_OP_ZERO_ARGS);
      ni[i] = h;
    } else {
      ni[i] = mh_pad_handle_to(in[i], (const char **)suffix, nsuffix);
    }
    if (step[i] == 0) {
      if (var_index[i] < 0) {
        ns[i] = mh_make_handle_descs((const char *const *)common, ncommon,
                                     "V", MH_OP_ZERO_ARGS);
      } else {
        const char *one[1] = { vt[i] };
        int64_t id = mh_make_handle_descs(one, 1, vt[i], MH_OP_IDENTITY);
        ns[i] = mh_drop_to_match_descs(id, 0, (const char **)common, ncommon, var_index[i]);
      }
    } else {
      ns[i] = mh_pad_handle_to(step[i], (const char **)common, ncommon);
    }
    if (pred[i] == 0) {
      const char *r = "Z";
      int64_t h = mh_make_handle_descs((const char *const *)common, ncommon, r, MH_OP_CONSTANT);
      mh_handle_state(h)->value = 1;
      np[i] = h;
    } else {
      np[i] = mh_pad_handle_to(pred[i], (const char **)common, ncommon);
    }
    if (fini[i] == 0) {
      nf[i] = mh_make_handle_descs((const char *const *)common, ncommon,
                                   loopret, MH_OP_ZERO_ARGS);
    } else {
      nf[i] = mh_pad_handle_to(fini[i], (const char **)common, ncommon);
    }
    ni[i] = jc_mh_as_fixed_arity(ni[i]);
    ns[i] = jc_mh_as_fixed_arity(ns[i]);
    np[i] = jc_mh_as_fixed_arity(np[i]);
    nf[i] = jc_mh_as_fixed_arity(nf[i]);
  }
  int64_t h = mh_make_handle_descs((const char *const *)suffix, nsuffix, loopret, MH_OP_LOOP);
  MhLoop *lp = (MhLoop *)GC_MALLOC(sizeof(MhLoop));
  lp->nclauses = nclauses;
  lp->nvars = nvars;
  lp->nargs = nsuffix;
  lp->init = ni; lp->step = ns; lp->pred = np; lp->fini = nf;
  lp->var_index = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)nclauses);
  for (int i = 0; i < nclauses; i++) lp->var_index[i] = var_index[i];
  mh_handle_state(h)->loop = lp;
  return h;
}

int64_t jc_mh_loop(int64_t clauses) {
  if (clauses == 0) jc_throw_null();
  jc_array *outer = (jc_array *)(intptr_t)clauses;
  if (outer->length <= 0) mh_illegal_arg("null or no clauses passed");
  int max = outer->length;
  int64_t *in = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(max + 1));
  int64_t *st = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(max + 1));
  int64_t *pr = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(max + 1));
  int64_t *fi = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(max + 1));
  int n = 0;
  for (int i = 0; i < max; i++) {
    int64_t sub = *(int64_t *)(outer->data + (size_t)i * 8);
    if (sub == 0) mh_illegal_arg("null clause in loop");
    jc_array *c = (jc_array *)(intptr_t)sub;
    if (c->length > 4)
      mh_illegal_arg("loop clause has more than four handles");
    int64_t vals[4] = {0, 0, 0, 0};
    int allnull = 1;
    for (int j = 0; j < c->length && j < 4; j++) {
      vals[j] = *(int64_t *)(c->data + (size_t)j * 8);
      if (vals[j] != 0) allnull = 0;
    }
    if (allnull) continue;
    in[n] = vals[0]; st[n] = vals[1]; pr[n] = vals[2]; fi[n] = vals[3];
    n++;
  }
  if (n == 0) mh_illegal_arg("loop has no non-empty clauses");
  return mh_build_loop(n, in, st, pr, fi);
}

int64_t jc_mh_while_loop(int64_t init, int64_t pred, int64_t body) {
  if (pred == 0 || body == 0) jc_throw_null();
  MhState *bst = mh_handle_state(body);
  int64_t fini = 0;
  if (!mh_desc_equal(bst->sig.ret, "V")) {
    jc_class *rk = mh_class_of_desc(bst->sig.ret);
    fini = jc_mh_identity((int64_t)(intptr_t)rk);
  }
  int64_t in[2] = {0, init};
  int64_t st[2] = {0, body};
  int64_t pr[2] = {pred, 0};
  int64_t fi[2] = {fini, 0};
  return mh_build_loop(2, in, st, pr, fi);
}

int64_t jc_mh_do_while_loop(int64_t init, int64_t body, int64_t pred) {
  if (body == 0 || pred == 0) jc_throw_null();
  MhState *bst = mh_handle_state(body);
  int64_t fini = 0;
  if (!mh_desc_equal(bst->sig.ret, "V")) {
    jc_class *rk = mh_class_of_desc(bst->sig.ret);
    fini = jc_mh_identity((int64_t)(intptr_t)rk);
  }
  int64_t in[1] = {init};
  int64_t st[1] = {body};
  int64_t pr[1] = {pred};
  int64_t fi[1] = {fini};
  return mh_build_loop(1, in, st, pr, fi);
}

int64_t jc_mh_counted_loop3(int64_t iterations, int64_t init, int64_t body) {
  if (iterations == 0 || body == 0) jc_throw_null();
  MhState *itst = mh_handle_state(iterations);
  if (!mh_desc_equal(itst->sig.ret, "I"))
    mh_illegal_arg("countedLoop iterations must return int");
  int64_t start = mh_make_handle_descs((const char *const *)itst->sig.params,
                                       itst->sig.nparams, "I", MH_OP_ZERO_ARGS);
  return jc_mh_counted_loop4(start, iterations, init, body);
}

int64_t jc_mh_counted_loop4(int64_t start, int64_t end, int64_t init, int64_t body) {
  if (start == 0 || end == 0 || body == 0) jc_throw_null();
  MhState *sst = mh_handle_state(start);
  MhState *est = mh_handle_state(end);
  MhState *bst = mh_handle_state(body);
  if (!mh_desc_equal(sst->sig.ret, "I") || !mh_desc_equal(est->sig.ret, "I"))
    mh_illegal_arg("countedLoop start and end must return int");
  const char *vre = bst->sig.ret;
  int has_v = !mh_desc_equal(vre, "V");
  if (has_v) {
    if (bst->sig.nparams < 1 || !mh_desc_equal(bst->sig.params[0], vre))
      mh_illegal_arg("countedLoop body must accept its return type");
  }
  int ci = has_v ? 1 : 0;
  if (bst->sig.nparams <= ci || !mh_desc_equal(bst->sig.params[ci], "I"))
    mh_illegal_arg("countedLoop body must accept int counter");
  int explicit_args = bst->sig.nparams - ci - 1;
  char *outer[16];
  int nouter = 0;
  if (explicit_args == 0) {
    nouter = est->sig.nparams;
    for (int i = 0; i < nouter; i++) outer[i] = est->sig.params[i];
  } else {
    nouter = explicit_args;
    for (int i = 0; i < nouter; i++) outer[i] = bst->sig.params[ci + 1 + i];
  }
  for (int i = 0; i < nouter; i++) {
    if (i < sst->sig.nparams && !mh_desc_equal(sst->sig.params[i], outer[i]))
      mh_illegal_arg("countedLoop start parameter types differ");
    if (i < est->sig.nparams && !mh_desc_equal(est->sig.params[i], outer[i]))
      mh_illegal_arg("countedLoop end parameter types differ");
  }
  if (sst->sig.nparams > nouter || est->sig.nparams > nouter)
    mh_illegal_arg("countedLoop start/end have too many parameters");
  if (init != 0) {
    MhState *ist = mh_handle_state(init);
    if (!mh_desc_equal(ist->sig.ret, vre))
      mh_illegal_arg("countedLoop init return type differs from body");
    if (ist->sig.nparams > nouter)
      mh_illegal_arg("countedLoop init has too many parameters");
    for (int i = 0; i < ist->sig.nparams; i++)
      if (!mh_desc_equal(ist->sig.params[i], outer[i]))
        mh_illegal_arg("countedLoop init parameter types differ");
  }
  int64_t new_init = init;
  if (new_init == 0) {
    new_init = mh_make_handle_descs((const char *const *)outer, nouter, vre, MH_OP_ZERO_ARGS);
  } else {
    new_init = mh_pad_handle_to(new_init, (const char **)outer, nouter);
  }
  int64_t new_start = mh_pad_handle_to(start, (const char **)outer, nouter);
  int64_t new_end = mh_pad_handle_to(end, (const char **)outer, nouter);
  char *bparams[18];
  int bn = 0;
  if (has_v) bparams[bn++] = (char *)vre;
  bparams[bn++] = mh_strdup("I");
  for (int i = 0; i < nouter; i++) bparams[bn++] = outer[i];
  int64_t new_body = mh_pad_handle_to(body, (const char **)bparams, bn);
  int64_t h = mh_make_handle_descs((const char *const *)outer, nouter, vre, MH_OP_COUNTED_LOOP);
  MhState *st = mh_handle_state(h);
  st->target = new_body;
  st->target2 = new_start;
  st->target3 = new_end;
  st->callsite = new_init;
  st->aux = has_v ? 1 : 0;
  st->aux2 = nouter;
  return h;
}

int64_t jc_mh_iterated_loop(int64_t iterator, int64_t init, int64_t body) {
  if (body == 0) jc_throw_null();
  MhState *bst = mh_handle_state(body);
  const char *vre = bst->sig.ret;
  int has_v = !mh_desc_equal(vre, "V");
  int ti = has_v ? 1 : 0;
  if (bst->sig.nparams <= ti)
    mh_illegal_arg("iteratedLoop body missing element parameter");
  const char *tdesc = bst->sig.params[ti];
  int explicit_args = bst->sig.nparams - ti - 1;
  MhState *itst = iterator != 0 ? mh_handle_state(iterator) : NULL;
  char *outer[16];
  int nouter = 0;
  const char *iterable_desc = "Ljava/lang/Iterable;";
  if (iterator != 0) {
    if (explicit_args == 0) {
      nouter = itst->sig.nparams;
      for (int i = 0; i < nouter; i++) outer[i] = itst->sig.params[i];
    } else {
      nouter = explicit_args;
      for (int i = 0; i < nouter; i++) outer[i] = bst->sig.params[ti + 1 + i];
    }
    if (itst->sig.nparams > nouter)
      mh_illegal_arg("iteratedLoop iterator has too many parameters");
    for (int i = 0; i < itst->sig.nparams; i++)
      if (!mh_desc_equal(itst->sig.params[i], outer[i]))
        mh_illegal_arg("iteratedLoop iterator parameter types differ");
    jc_class *itr = jc_class_for_name("java/util/Iterator");
    jc_class *retk = mh_class_of_desc(itst->sig.ret);
    if (itr == NULL || retk == NULL || !mh_class_assignable_from(retk, itr))
      mh_illegal_arg("iteratedLoop iterator must return Iterator");
  } else {
    if (explicit_args == 0) {
      nouter = 1;
      outer[0] = mh_strdup(iterable_desc);
    } else {
      nouter = explicit_args;
      for (int i = 0; i < nouter; i++) outer[i] = bst->sig.params[ti + 1 + i];
    }
    jc_class *itk = jc_class_for_name("java/lang/Iterable");
    jc_class *first = mh_class_of_desc(outer[0]);
    if (itk == NULL || first == NULL || !mh_class_assignable_from(first, itk))
      mh_illegal_arg("iteratedLoop first argument must be Iterable");
  }
  if (init != 0) {
    MhState *ist = mh_handle_state(init);
    if (!mh_desc_equal(ist->sig.ret, vre))
      mh_illegal_arg("iteratedLoop init return type differs");
    if (ist->sig.nparams > nouter)
      mh_illegal_arg("iteratedLoop init has too many parameters");
    for (int i = 0; i < ist->sig.nparams; i++)
      if (!mh_desc_equal(ist->sig.params[i], outer[i]))
        mh_illegal_arg("iteratedLoop init parameter types differ");
  }
  int64_t new_init = init;
  if (new_init == 0)
    new_init = mh_make_handle_descs((const char *const *)outer, nouter, vre, MH_OP_ZERO_ARGS);
  else
    new_init = mh_pad_handle_to(new_init, (const char **)outer, nouter);
  int64_t new_iter = 0;
  if (iterator != 0)
    new_iter = mh_pad_handle_to(iterator, (const char **)outer, nouter);
  char *bparams[18];
  int bn = 0;
  if (has_v) bparams[bn++] = (char *)vre;
  bparams[bn++] = mh_strdup(tdesc);
  for (int i = 0; i < nouter; i++) bparams[bn++] = outer[i];
  int64_t new_body = mh_pad_handle_to(body, (const char **)bparams, bn);
  int64_t h = mh_make_handle_descs((const char *const *)outer, nouter, vre, MH_OP_ITERATED_LOOP);
  MhState *st = mh_handle_state(h);
  st->target = new_body;
  st->target2 = new_init;
  st->target3 = new_iter;
  st->aux = has_v ? 1 : 0;
  st->aux2 = nouter;
  st->elem_desc = mh_strdup(tdesc);
  return h;
}

int64_t jc_mh_try_finally(int64_t target, int64_t cleanup) {
  if (target == 0 || cleanup == 0) jc_throw_null();
  MhState *tst = mh_handle_state(target);
  MhState *cst = mh_handle_state(cleanup);
  if (!mh_desc_equal(tst->sig.ret, cst->sig.ret))
    mh_illegal_arg("tryFinally target and cleanup return types differ");
  int has_res = !mh_desc_equal(tst->sig.ret, "V");
  int ci = has_res ? 2 : 1;
  if (cst->sig.nparams < ci)
    mh_illegal_arg("tryFinally cleanup missing required parameters");
  jc_class *thr = jc_class_for_name("java/lang/Throwable");
  jc_class *p0 = mh_class_of_desc(cst->sig.params[0]);
  if (thr == NULL || p0 == NULL || !mh_class_assignable_from(thr, p0))
    mh_illegal_arg("tryFinally cleanup first parameter must be Throwable");
  if (has_res && !mh_desc_equal(cst->sig.params[1], tst->sig.ret))
    mh_illegal_arg("tryFinally cleanup result parameter type differs");
  int extra = cst->sig.nparams - ci;
  if (extra > tst->sig.nparams)
    mh_illegal_arg("tryFinally cleanup has too many parameters");
  for (int i = 0; i < extra; i++)
    if (!mh_desc_equal(cst->sig.params[ci + i], tst->sig.params[i]))
      mh_illegal_arg("tryFinally cleanup parameter types differ");
  int64_t h = mh_new_handle(&tst->sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_TRY_FINALLY;
  st->target = target;
  st->target2 = cleanup;
  return h;
}

int64_t jc_mh_varhandle_invoker(int64_t mode_obj, int64_t type, int32_t exact) {
  if (mode_obj == 0 || type == 0) jc_throw_null();
  int32_t op = jc_varhandle_access_mode_op(jc_enum_ordinal(mode_obj));
  if (op == 0) mh_illegal_arg("bad VarHandle access mode");
  MhSig ts;
  const char *td = mh_type_obj_desc(type);
  if (!mh_parse_sig_desc(td, &ts)) mh_wrong_type("bad invoker type");
  if (ts.nparams > 4) mh_illegal_arg("too many VarHandle coordinates");
  MhSig hs;
  memset(&hs, 0, sizeof hs);
  hs.nparams = ts.nparams + 1;
  hs.params[0] = mh_strdup("Ljava/lang/invoke/VarHandle;");
  for (int i = 0; i < ts.nparams; i++) hs.params[i + 1] = mh_strdup(ts.params[i]);
  hs.ret = mh_strdup(ts.ret);
  int64_t h = mh_new_handle(&hs);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_VARHANDLE_INVOKER;
  st->aux = op;
  st->aux2 = exact ? 1 : 0;
  st->invoker_desc = mh_strdup(td);
  return h;
}


/* ------------------------------------------------- MethodHandleInfo / unreflect */

static int64_t mh_info_new(MhInfo *info) {
  int64_t obj = mh_alloc_object("java/lang/invoke/MethodHandleInfo");
  *(MhInfo **)((char *)(intptr_t)obj + 8) = info;
  return obj;
}

static MhInfo *mh_info_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  MhInfo *info = *(MhInfo **)((char *)(intptr_t)obj + 8);
  if (info == NULL) jc_throw_null();
  return info;
}

static int mh_ref_kind_for_state(MhState *st) {
  switch (st->op) {
    case MH_OP_FIELD_GET: return 1;
    case MH_OP_STATIC_FIELD_GET: return 2;
    case MH_OP_FIELD_SET: return 3;
    case MH_OP_STATIC_FIELD_SET: return 4;
    case MH_OP_VIRTUAL: {
      jc_class *d = st->decl != NULL ? st->decl : st->owner;
      if (d != NULL && (d->access_flags & 0x0200) != 0) return 9;
      return 5;
    }
    case MH_OP_BUILTIN_VIRTUAL: {
      jc_class *d = st->decl != NULL ? st->decl : st->owner;
      if (d != NULL && (d->access_flags & 0x0200) != 0) return 9;
      return 5;
    }
    case MH_OP_STATIC:
    case MH_OP_BUILTIN_STATIC: return 6;
    case MH_OP_SPECIAL: return 7;
    case MH_OP_CTOR: return 8;
    case MH_OP_INTERFACE: return 9;
  }
  return 0;
}

static int64_t mh_reveal_info(int64_t mh, int64_t lookup) {
  if (mh == 0) jc_throw_null();
  MhState *st = mh_handle_state(mh);
  int rk = mh_ref_kind_for_state(st);
  if (rk == 0) mh_illegal_arg("not a direct method handle");
  jc_class *decl = st->decl != NULL ? st->decl : st->owner;
  if (lookup != 0 && decl != NULL) {
    MhLookup *lk = mh_lookup_state(lookup);
    if (!mh_lookup_class_allowed(lk, decl))
      mh_throw("java/lang/IllegalAccessException", "not accessible");
  }
  MhInfo *info = (MhInfo *)GC_MALLOC(sizeof(MhInfo));
  memset(info, 0, sizeof *info);
  info->ref_kind = rk;
  info->declaring = decl;
  info->name = mh_strdup(st->name != NULL ? st->name : "");
  info->mdesc = mh_strdup(st->mdesc != NULL ? st->mdesc : "");
  info->access = st->access;
  info->is_field = rk >= 1 && rk <= 4;
  info->field_static = rk == 2 || rk == 4;
  info->field_set = rk == 3 || rk == 4;
  info->ctor = rk == 8;
  return mh_info_new(info);
}

int64_t jc_mh_lookup_reveal_direct(int64_t lookup, int64_t mh) {
  if (lookup == 0) jc_throw_null();
  return mh_reveal_info(mh, lookup);
}

int64_t jc_mh_reflect_as(int64_t expected, int64_t mh) {
  int64_t info = mh_reveal_info(mh, 0);
  return jc_mh_info_reflect_as(info, expected, 0);
}

int32_t jc_mh_info_reference_kind(int64_t info_obj) {
  return mh_info_of(info_obj)->ref_kind;
}

int64_t jc_mh_info_declaring_class(int64_t info_obj) {
  MhInfo *info = mh_info_of(info_obj);
  return (int64_t)(intptr_t)info->declaring;
}

int64_t jc_mh_info_name(int64_t info_obj) {
  MhInfo *info = mh_info_of(info_obj);
  return jc_string_from_utf8(info->name != NULL ? info->name : "",
                             (int32_t)strlen(info->name != NULL ? info->name : ""));
}

int64_t jc_mh_info_method_type(int64_t info_obj) {
  MhInfo *info = mh_info_of(info_obj);
  if (info->is_field) {
    char buf[1024];
    if (info->field_set)
      snprintf(buf, sizeof buf, "(%s)V", info->mdesc);
    else
      snprintf(buf, sizeof buf, "()%s", info->mdesc);
    return mh_make_type_obj(buf);
  }
  return mh_make_type_obj(info->mdesc);
}

int32_t jc_mh_info_modifiers(int64_t info_obj) {
  return mh_info_of(info_obj)->access;
}

int32_t jc_mh_info_is_var_args(int64_t info_obj) {
  MhInfo *info = mh_info_of(info_obj);
  if (info->ref_kind < 5) return 0;
  return (info->access & 0x0080) != 0;
}

int64_t jc_mh_info_reflect_as(int64_t info_obj, int64_t expected, int64_t lookup) {
  MhInfo *info = mh_info_of(info_obj);
  if (expected == 0) jc_throw_null();
  jc_class *exp = (jc_class *)(intptr_t)expected;
  jc_class *decl = info->declaring;
  if (decl == NULL) mh_illegal_arg("member has no declaring class");
  int64_t member = 0;
  if (info->is_field) {
    member = jc_reflect_field_member(decl, info->name, info->mdesc);
  } else {
    member = jc_reflect_member_by_desc((int64_t)(intptr_t)decl, info->name, info->mdesc);
  }
  if (member == 0)
    mh_throw("java/lang/NoSuchMethodException", info->name);
  if (lookup != 0) {
    MhLookup *lk = mh_lookup_state(lookup);
    if (!mh_lookup_member_allowed(lk, decl, info->access, info->field_static ? NULL : decl))
      mh_throw("java/lang/IllegalAccessException", info->name);
  }
  jc_class *actual = jc_class_of(member);
  int ok = 0;
  if (exp == actual) ok = 1;
  else if (exp->name != NULL && actual != NULL && actual->name != NULL &&
           strcmp(exp->name, actual->name) == 0) ok = 1;
  else if (exp->name != NULL &&
           (strcmp(exp->name, "java/lang/Object") == 0 ||
            strcmp(exp->name, "java/lang/reflect/Member") == 0 ||
            strcmp(exp->name, "java/lang/reflect/AccessibleObject") == 0)) ok = 1;
  else if (actual != NULL && jc_instanceof(member, exp)) ok = 1;
  if (!ok) jc_throw_classcast();
  return member;
}

static const char *mh_ref_kind_name(int32_t kind) {
  switch (kind) {
    case 1: return "getField";
    case 2: return "getStatic";
    case 3: return "putField";
    case 4: return "putStatic";
    case 5: return "invokeVirtual";
    case 6: return "invokeStatic";
    case 7: return "invokeSpecial";
    case 8: return "newInvokeSpecial";
    case 9: return "invokeInterface";
  }
  return NULL;
}

int64_t jc_mh_reference_kind_to_string(int32_t kind) {
  const char *n = mh_ref_kind_name(kind);
  if (n == NULL) mh_illegal_arg("invalid reference kind");
  return jc_string_from_utf8(n, (int32_t)strlen(n));
}

static int64_t mh_info_format(int32_t kind, jc_class *cls, const char *name,
                              const char *mdesc) {
  const char *rk = mh_ref_kind_name(kind);
  if (rk == NULL) mh_illegal_arg("invalid reference kind");
  const char *cname = cls != NULL && cls->name != NULL ? cls->name : "?";
  char cbuf[512];
  size_t ci = 0;
  for (; cname[ci] != 0 && ci + 1 < sizeof cbuf; ci++)
    cbuf[ci] = cname[ci] == '/' ? '.' : cname[ci];
  cbuf[ci] = '\0';
  int64_t mt = mh_make_type_obj(mdesc);
  int64_t mts = jc_mt_toString(mt);
  char *mts8 = mh_to_utf8(mts);
  char buf[1536];
  int n = snprintf(buf, sizeof buf, "%s %s.%s:%s", rk, cbuf,
                   name != NULL ? name : "", mts8 != NULL ? mts8 : mdesc);
  return jc_string_from_utf8(buf, n);
}

int64_t jc_mh_info_to_string(int64_t info_obj) {
  MhInfo *info = mh_info_of(info_obj);
  if (info->is_field) {
    char desc[1024];
    if (info->field_set)
      snprintf(desc, sizeof desc, "(%s)V", info->mdesc);
    else
      snprintf(desc, sizeof desc, "()%s", info->mdesc);
    return mh_info_format(info->ref_kind, info->declaring, info->name, desc);
  }
  return mh_info_format(info->ref_kind, info->declaring, info->name, info->mdesc);
}

int64_t jc_mh_info_to_string_parts(int32_t kind, int64_t cls, int64_t name, int64_t type) {
  if (cls == 0 || name == 0 || type == 0) jc_throw_null();
  char *ns = mh_to_utf8(name);
  const char *md = mh_type_obj_desc(type);
  return mh_info_format(kind, (jc_class *)(intptr_t)cls, ns != NULL ? ns : "", md);
}

static int64_t mh_unreflect_varargs(int64_t h, int32_t access, const char *desc) {
  if (!(access & 0x0080)) return h;
  MhSig sig;
  if (!mh_parse_sig_desc(desc, &sig) || sig.nparams < 1) return h;
  const char *last = sig.params[sig.nparams - 1];
  jc_class *ak = mh_class_of_desc(last);
  if (ak == NULL || ak->kind != JC_KIND_ARRAY) return h;
  return jc_mh_as_varargs_collector(h, (int64_t)(intptr_t)ak);
}

static int64_t mh_unreflect_common(int64_t lookup, int64_t member, int mode, int64_t caller) {
  if (lookup == 0 || member == 0) jc_throw_null();
  int32_t kind = jc_member_kind(member); /* 2 field, 1 method/ctor */
  jc_class *owner = (jc_class *)(intptr_t)jc_member_class(member);
  const char *cname = jc_member_name_c(member);
  const char *cdesc = jc_member_desc_c(member);
  int32_t access = jc_reflect_member_modifiers(member);
  int is_static = (access & 0x0008) != 0;
  int accessible = jc_reflect_isAccessible(member);
  if (mode == 3 || mode == 4 || mode == 5) {
    if (kind != 2) mh_illegal_arg("member is not a field");
    jc_class *ft = mh_class_of_desc(cdesc);
    int64_t nstr = jc_string_from_utf8(cname, (int32_t)strlen(cname));
    if (mode == 3) {
      int64_t lk = accessible ? 0 : lookup;
      if (is_static)
        return mh_lookup_find_field_common_ex(lk, (int64_t)(intptr_t)owner, nstr,
                                               (int64_t)(intptr_t)ft, 1, 0, 0);
      return mh_lookup_find_field_common_ex(lk, (int64_t)(intptr_t)owner, nstr,
                                             (int64_t)(intptr_t)ft, 0, 0, 0);
    }
    if (mode == 4) {
      if (accessible && is_static && (access & 0x0010) != 0)
        mh_throw("java/lang/IllegalAccessException", "static final field has no write access");
      int64_t lk = accessible ? 0 : lookup;
      int allow_final = accessible && !is_static;
      return mh_lookup_find_field_common_ex(lk, (int64_t)(intptr_t)owner, nstr,
                                             (int64_t)(intptr_t)ft,
                                             is_static ? 1 : 0, 1, allow_final);
    }
    /* unreflectVarHandle ignores the Field accessible flag. */
    return jc_varhandle_new_field(lookup, (int64_t)(intptr_t)owner, nstr,
                                  (int64_t)(intptr_t)ft, is_static ? 1 : 0);
  }
  if (kind == 2) mh_illegal_arg("member is a field, not a method");
  int is_ctor = cname != NULL && strcmp(cname, "<init>") == 0;
  int64_t eff_lookup = lookup;
  if (mode != 1 && accessible)
    eff_lookup = mh_new_lookup_obj(owner, NULL, MH_MODE_FULL);
  if (mode == 2) {
    if (!is_ctor) mh_illegal_arg("member is not a constructor");
    int64_t type = mh_make_type_obj(cdesc);
    int64_t h = jc_mh_lookup_find_ctor(eff_lookup, (int64_t)(intptr_t)owner, type);
    return mh_unreflect_varargs(h, access, cdesc);
  }
  if (is_ctor) mh_illegal_arg("member is a constructor");
  int64_t nstr = jc_string_from_utf8(cname, (int32_t)strlen(cname));
  int64_t type = mh_make_type_obj(cdesc);
  if (mode == 0) {
    int64_t h;
    if (is_static)
      h = jc_mh_lookup_find_static(eff_lookup, (int64_t)(intptr_t)owner, nstr, type);
    else
      h = jc_mh_lookup_find_virtual(eff_lookup, (int64_t)(intptr_t)owner, nstr, type);
    return mh_unreflect_varargs(h, access, cdesc);
  }
  if (mode == 1) {
    if (is_static) mh_throw("java/lang/IllegalAccessException", "static method");
    if (caller == 0) jc_throw_null();
    int64_t h = jc_mh_lookup_find_special(lookup, (int64_t)(intptr_t)owner, nstr, type, caller);
    return mh_unreflect_varargs(h, access, cdesc);
  }
  mh_illegal_arg("bad unreflect mode");
  return 0;
}

int64_t jc_mh_lookup_unreflect(int64_t lookup, int64_t member) {
  return mh_unreflect_common(lookup, member, 0, 0);
}
int64_t jc_mh_lookup_unreflect_special(int64_t lookup, int64_t member, int64_t caller) {
  return mh_unreflect_common(lookup, member, 1, caller);
}
int64_t jc_mh_lookup_unreflect_ctor(int64_t lookup, int64_t member) {
  return mh_unreflect_common(lookup, member, 2, 0);
}
int64_t jc_mh_lookup_unreflect_getter(int64_t lookup, int64_t member) {
  return mh_unreflect_common(lookup, member, 3, 0);
}
int64_t jc_mh_lookup_unreflect_setter(int64_t lookup, int64_t member) {
  return mh_unreflect_common(lookup, member, 4, 0);
}
int64_t jc_mh_lookup_unreflect_varhandle(int64_t lookup, int64_t member) {
  return mh_unreflect_common(lookup, member, 5, 0);
}

int64_t jc_mh_toString(int64_t mh) {
  MhState *st = mh_handle_state(mh);
  char *desc = mh_sig_desc_of(&st->sig);
  int64_t mt = mh_make_type_obj(desc);
  int64_t mts = jc_mt_toString(mt);
  char *ts = mh_to_utf8(mts);
  char buf[512];
  int n = snprintf(buf, sizeof buf, "MethodHandle%s", ts != NULL ? ts : desc);
  return jc_string_from_utf8(buf, n);
}

/* ------------------------------------------------------------- MethodType */

static int64_t mh_make_mt_from_desc(const char *desc) {
  MhSig sig;
  if (!mh_parse_sig_desc(desc, &sig)) mh_illegal_arg("bad method descriptor");
  return mh_make_type_obj(desc);
}

int64_t jc_mt_of1(int64_t rtype) {
  char *r = mh_desc_of_class((jc_class *)(intptr_t)rtype);
  char *buf = (char *)GC_MALLOC(strlen(r) + 3);
  snprintf(buf, strlen(r) + 3, "()%s", r);
  return mh_make_type_obj(buf);
}

int64_t jc_mt_of2(int64_t rtype, int64_t ptype) {
  char *r = mh_desc_of_class((jc_class *)(intptr_t)rtype);
  char *p = mh_desc_of_class((jc_class *)(intptr_t)ptype);
  char *buf = (char *)GC_MALLOC(strlen(r) + strlen(p) + 4);
  snprintf(buf, strlen(r) + strlen(p) + 4, "(%s)%s", p, r);
  return mh_make_type_obj(buf);
}

int64_t jc_mt_of2_var(int64_t rtype, int64_t ptype0, int64_t ptypes) {
  char *r = mh_desc_of_class((jc_class *)(intptr_t)rtype);
  char *p0 = mh_desc_of_class((jc_class *)(intptr_t)ptype0);
  const char *rest = "";
  size_t rest_len = 0;
  char *rest_buf = (char *)GC_MALLOC(1);
  rest_buf[0] = 0;
  if (ptypes != 0) {
    jc_array *a = (jc_array *)(intptr_t)ptypes;
    size_t total = 0;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t cls = *(int64_t *)(a->data + (size_t)i * 8);
      char *d = mh_desc_of_class((jc_class *)(intptr_t)cls);
      total += strlen(d);
    }
    rest_buf = (char *)GC_MALLOC(total + 1);
    size_t n = 0;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t cls = *(int64_t *)(a->data + (size_t)i * 8);
      char *d = mh_desc_of_class((jc_class *)(intptr_t)cls);
      memcpy(rest_buf + n, d, strlen(d));
      n += strlen(d);
    }
    rest_buf[n] = 0;
    rest_len = n;
  }
  rest = rest_buf;
  size_t cap = strlen(r) + strlen(p0) + rest_len + 4;
  char *buf = (char *)GC_MALLOC(cap);
  snprintf(buf, cap, "(%s%s)%s", p0, rest, r);
  (void)rest_buf;
  return mh_make_type_obj(buf);
}

int64_t jc_mt_of_array(int64_t rtype, int64_t ptypes) {
  char *r = mh_desc_of_class((jc_class *)(intptr_t)rtype);
  char *params = (char *)GC_MALLOC(1);
  params[0] = 0;
  size_t total = 0;
  if (ptypes != 0) {
    jc_array *a = (jc_array *)(intptr_t)ptypes;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t cls = *(int64_t *)(a->data + (size_t)i * 8);
      total += strlen(mh_desc_of_class((jc_class *)(intptr_t)cls));
    }
    params = (char *)GC_MALLOC(total + 1);
    size_t n = 0;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t cls = *(int64_t *)(a->data + (size_t)i * 8);
      char *d = mh_desc_of_class((jc_class *)(intptr_t)cls);
      memcpy(params + n, d, strlen(d));
      n += strlen(d);
    }
    params[n] = 0;
  }
  size_t cap = strlen(r) + strlen(params) + 4;
  char *buf = (char *)GC_MALLOC(cap);
  snprintf(buf, cap, "(%s)%s", params, r);
  return mh_make_type_obj(buf);
}

int64_t jc_mt_of_list(int64_t rtype, int64_t list) {
  if (list == 0) jc_throw_null();
  jc_class *list_cls = jc_class_of(list);
  jc_class *iface = jc_class_for_name("java/util/List");
  void *size_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "size", "()I") : NULL;
  void *get_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "get", "(I)Ljava/lang/Object;") : NULL;
  int32_t n = size_fn ? (int32_t)mh_call_fn(size_fn, (int64_t[]){list}, 1) : jc_list_size(list);
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  for (int32_t i = 0; i < n; i++) {
    int64_t cls = get_fn ? mh_call_fn(get_fn, (int64_t[]){list, i}, 2) : jc_list_get(list, i);
    *(int64_t *)(a->data + (size_t)i * 8) = cls;
  }
  return jc_mt_of_array(rtype, (int64_t)(intptr_t)a);
}

int64_t jc_mt_of_mt(int64_t rtype, int64_t ptype) {
  /* methodType(rtype, MethodType) uses ptype's parameter types? JDK semantics:
   * returns methodType(rtype, ptype.parameterList()). */
  const char *pd = mh_type_obj_desc(ptype);
  MhSig ps;
  if (!mh_parse_sig_desc(pd, &ps)) mh_illegal_arg("bad MethodType");
  char *r = mh_desc_of_class((jc_class *)(intptr_t)rtype);
  size_t total = 0;
  for (int i = 0; i < ps.nparams; i++) total += strlen(ps.params[i]);
  size_t cap = total + strlen(r) + 4;
  char *buf = (char *)GC_MALLOC(cap);
  size_t n = 0;
  buf[n++] = '(';
  for (int i = 0; i < ps.nparams; i++) {
    size_t l = strlen(ps.params[i]);
    memcpy(buf + n, ps.params[i], l);
    n += l;
  }
  buf[n++] = ')';
  size_t rl = strlen(r);
  memcpy(buf + n, r, rl);
  n += rl;
  buf[n] = 0;
  return mh_make_type_obj(buf);
}

int64_t jc_mh_method_type_from_desc(const char *desc) {
  if (desc == NULL) mh_wrong_type("bad method type descriptor");
  return mh_make_type_obj(desc);
}

int64_t jc_mh_make_varhandle(int64_t vh, int32_t op, const char *desc) {
  MhSig sig;
  if (!mh_parse_sig_desc(desc, &sig)) mh_wrong_type("bad VarHandle descriptor");
  int64_t h = mh_new_handle(&sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_VARHANDLE;
  st->target = vh;
  st->aux = op;
  st->array_desc = mh_strdup(desc);
  return h;
}

static int64_t mh_mt_generic_n(int32_t n, int32_t object_last) {
  if (n < 0) mh_illegal_arg("negative parameter count");
  if (n > 20) mh_illegal_arg("too many parameters");
  MhSig sig;
  memset(&sig, 0, sizeof sig);
  int total = n + (object_last ? 1 : 0);
  sig.nparams = total;
  for (int i = 0; i < n; i++) sig.params[i] = mh_strdup("Ljava/lang/Object;");
  if (object_last) sig.params[n] = mh_strdup("[Ljava/lang/Object;");
  sig.ret = mh_strdup("Ljava/lang/Object;");
  return mh_make_type_obj(mh_build_desc(&sig));
}
int64_t jc_mt_generic_n(int32_t n) { return mh_mt_generic_n(n, 0); }
int64_t jc_mt_generic_n_last(int32_t n, int32_t last) { return mh_mt_generic_n(n, last); }

int64_t jc_mt_from_desc(int64_t desc, int64_t loader) {
  (void)loader;
  if (desc == 0) jc_throw_null();
  char *d = mh_to_utf8(desc);
  return mh_make_mt_from_desc(d);
}

int64_t jc_mt_to_desc(int64_t mt) {
  return jc_string_from_utf8(mh_type_obj_desc(mt), (int32_t)strlen(mh_type_obj_desc(mt)));
}

static char *mh_type_display(const char *t) {
  if (t[0] == 'L') {
    char *out = mh_strdup(t + 1);
    size_t n = strlen(out);
    if (n > 0 && out[n - 1] == ';') out[n - 1] = 0;
    char *slash = strrchr(out, '/');
    char *base = slash != NULL ? slash + 1 : out;
    char *dollar = strrchr(base, '$');
    if (dollar != NULL && dollar[1] != 0) base = dollar + 1;
    return mh_strdup(base);
  }
  if (t[0] == '[') {
    int dims = 0;
    while (t[dims] == '[') dims++;
    char *base = mh_type_display(t + dims);
    size_t bl = strlen(base);
    char *out = (char *)GC_MALLOC(bl + (size_t)dims * 2 + 1);
    memcpy(out, base, bl);
    size_t n = bl;
    for (int i = 0; i < dims; i++) { out[n++] = '['; out[n++] = ']'; }
    out[n] = 0;
    return out;
  }
  switch (t[0]) {
    case 'Z': return mh_strdup("boolean");
    case 'B': return mh_strdup("byte");
    case 'C': return mh_strdup("char");
    case 'S': return mh_strdup("short");
    case 'I': return mh_strdup("int");
    case 'J': return mh_strdup("long");
    case 'F': return mh_strdup("float");
    case 'D': return mh_strdup("double");
    case 'V': return mh_strdup("void");
  }
  return mh_strdup(t);
}

int64_t jc_mt_toString(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '(');
  for (int i = 0; i < sig.nparams; i++) {
    if (i > 0) jc_sb_append_char(sb, ',');
    char *pd = mh_type_display(sig.params[i]);
    jc_sb_append_str(sb, jc_string_from_utf8(pd, (int32_t)strlen(pd)));
  }
  jc_sb_append_char(sb, ')');
  char *r = mh_type_display(sig.ret);
  jc_sb_append_str(sb, jc_string_from_utf8(r, (int32_t)strlen(r)));
  return jc_sb_to_string(sb);
}

int64_t jc_mt_param_count(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) return 0;
  return sig.nparams;
}

int64_t jc_mt_param_type(int64_t mt, int32_t idx) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) return 0;
  if (idx < 0 || idx >= sig.nparams)
    mh_throw("java/lang/ArrayIndexOutOfBoundsException", "parameterType");
  jc_class *k = mh_class_of_desc(sig.params[idx]);
  return (int64_t)(intptr_t)k;
}

int64_t jc_mt_return_type(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) return 0;
  return (int64_t)(intptr_t)mh_class_of_desc(sig.ret);
}

int64_t jc_mt_last_param_type(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) return 0;
  if (sig.nparams == 0) return 0;
  return (int64_t)(intptr_t)mh_class_of_desc(sig.params[sig.nparams - 1]);
}

int64_t jc_mt_param_array(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *a = (jc_array *)jc_newarray(arrk, sig.nparams, 8);
  for (int i = 0; i < sig.nparams; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = (int64_t)(intptr_t)mh_class_of_desc(sig.params[i]);
  return (int64_t)(intptr_t)a;
}

int64_t jc_mt_param_list(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  jc_class *listk = jc_class_for_name("java/util/ArrayList");
  void *o = jc_alloc(listk);
  jc_list_init((int64_t)(intptr_t)o);
  for (int i = 0; i < sig.nparams; i++)
    jc_list_add((int64_t)(intptr_t)o, (int64_t)(intptr_t)mh_class_of_desc(sig.params[i]));
  return (int64_t)(intptr_t)o;
}

int64_t jc_mt_has_primitives(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) return 0;
  if (!mh_is_ref_desc(sig.ret)) return 1;
  for (int i = 0; i < sig.nparams; i++) if (!mh_is_ref_desc(sig.params[i])) return 1;
  return 0;
}

int64_t jc_mt_has_wrappers(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) return 0;
  for (int i = 0; i < sig.nparams; i++) {
    jc_class *k = mh_class_of_desc(sig.params[i]);
    if (k != NULL && mh_wrapper_kind(k) != 0) return 1;
  }
  jc_class *rk = mh_class_of_desc(sig.ret);
  return rk != NULL && mh_wrapper_kind(rk) != 0;
}

int64_t jc_mt_change_return(int64_t mt, int64_t cls) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  sig.ret = mh_desc_of_class((jc_class *)(intptr_t)cls);
  return mh_make_type_obj(mh_build_desc(&sig));
}

int64_t jc_mt_change_param(int64_t mt, int32_t idx, int64_t cls) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  if (idx < 0 || idx >= sig.nparams) mh_throw("java/lang/ArrayIndexOutOfBoundsException", "changeParameterType");
  sig.params[idx] = mh_desc_of_class((jc_class *)(intptr_t)cls);
  return mh_make_type_obj(mh_build_desc(&sig));
}

static int64_t mh_mt_insert_classes(int64_t mt, int32_t idx, int64_t *classes, int n) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  if (idx < 0 || idx > sig.nparams) mh_throw("java/lang/IndexOutOfBoundsException", "insertParameterTypes");
  MhSig out;
  memset(&out, 0, sizeof out);
  int oi = 0;
  for (int i = 0; i < idx; i++) out.params[oi++] = mh_strdup(sig.params[i]);
  for (int i = 0; i < n; i++)
    out.params[oi++] = mh_desc_of_class((jc_class *)(intptr_t)classes[i]);
  for (int i = idx; i < sig.nparams; i++) out.params[oi++] = mh_strdup(sig.params[i]);
  out.nparams = oi;
  out.ret = mh_strdup(sig.ret);
  return mh_make_type_obj(mh_build_desc(&out));
}

int64_t jc_mt_insert_params(int64_t mt, int32_t idx, int64_t classes) {
  if (classes == 0) {
    return mh_mt_insert_classes(mt, idx, NULL, 0);
  }
  jc_array *a = (jc_array *)(intptr_t)classes;
  int n = a->length;
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  for (int i = 0; i < n; i++) items[i] = *(int64_t *)(a->data + (size_t)i * 8);
  return mh_mt_insert_classes(mt, idx, items, n);
}

int64_t jc_mt_insert_params_list(int64_t mt, int32_t idx, int64_t list) {
  if (list == 0) return mh_mt_insert_classes(mt, idx, NULL, 0);
  jc_class *list_cls = jc_class_of(list);
  jc_class *iface = jc_class_for_name("java/util/List");
  void *size_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "size", "()I") : NULL;
  void *get_fn = iface ? jc_itab_lookup_opt(list_cls, iface, "get", "(I)Ljava/lang/Object;") : NULL;
  int32_t n = size_fn ? (int32_t)mh_call_fn(size_fn, (int64_t[]){list}, 1) : jc_list_size(list);
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++)
    items[i] = get_fn ? mh_call_fn(get_fn, (int64_t[]){list, i}, 2) : jc_list_get(list, i);
  return mh_mt_insert_classes(mt, idx, items, n);
}

int64_t jc_mt_append_params(int64_t mt, int64_t classes) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  return jc_mt_insert_params(mt, sig.nparams, classes);
}

int64_t jc_mt_append_params_list(int64_t mt, int64_t list) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  return jc_mt_insert_params_list(mt, sig.nparams, list);
}

int64_t jc_mt_drop_params(int64_t mt, int32_t start, int32_t end) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  if (start < 0 || end < start || end > sig.nparams)
    mh_throw("java/lang/IndexOutOfBoundsException", "dropParameterTypes");
  MhSig out;
  memset(&out, 0, sizeof out);
  int oi = 0;
  for (int i = 0; i < start; i++) out.params[oi++] = mh_strdup(sig.params[i]);
  for (int i = end; i < sig.nparams; i++) out.params[oi++] = mh_strdup(sig.params[i]);
  out.nparams = oi;
  out.ret = mh_strdup(sig.ret);
  return mh_make_type_obj(mh_build_desc(&out));
}

static char *mh_wrap_desc(const char *t, int wrap) {
  if (wrap && !mh_is_ref_desc(t)) {
    switch (t[0]) {
      case 'Z': return mh_strdup("Ljava/lang/Boolean;");
      case 'B': return mh_strdup("Ljava/lang/Byte;");
      case 'C': return mh_strdup("Ljava/lang/Character;");
      case 'S': return mh_strdup("Ljava/lang/Short;");
      case 'I': return mh_strdup("Ljava/lang/Integer;");
      case 'J': return mh_strdup("Ljava/lang/Long;");
      case 'F': return mh_strdup("Ljava/lang/Float;");
      case 'D': return mh_strdup("Ljava/lang/Double;");
      case 'V': return mh_strdup("Ljava/lang/Void;");
    }
  }
  if (!wrap && t[0] == 'L') {
    if (strcmp(t, "Ljava/lang/Void;") == 0) return mh_strdup("V");
    if (strcmp(t, "Ljava/lang/Boolean;") == 0) return mh_strdup("Z");
    if (strcmp(t, "Ljava/lang/Byte;") == 0) return mh_strdup("B");
    if (strcmp(t, "Ljava/lang/Character;") == 0) return mh_strdup("C");
    if (strcmp(t, "Ljava/lang/Short;") == 0) return mh_strdup("S");
    if (strcmp(t, "Ljava/lang/Integer;") == 0) return mh_strdup("I");
    if (strcmp(t, "Ljava/lang/Long;") == 0) return mh_strdup("J");
    if (strcmp(t, "Ljava/lang/Float;") == 0) return mh_strdup("F");
    if (strcmp(t, "Ljava/lang/Double;") == 0) return mh_strdup("D");
  }
  return mh_strdup(t);
}

static int64_t mh_mt_wrap_unwrap(int64_t mt, int wrap) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  MhSig out;
  memset(&out, 0, sizeof out);
  out.ret = mh_wrap_desc(sig.ret, wrap);
  out.nparams = sig.nparams;
  for (int i = 0; i < sig.nparams; i++) out.params[i] = mh_wrap_desc(sig.params[i], wrap);
  return mh_make_type_obj(mh_build_desc(&out));
}

int64_t jc_mt_generic(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  MhSig out;
  memset(&out, 0, sizeof out);
  out.ret = mh_strdup("Ljava/lang/Object;");
  out.nparams = sig.nparams;
  for (int i = 0; i < sig.nparams; i++) out.params[i] = mh_strdup("Ljava/lang/Object;");
  return mh_make_type_obj(mh_build_desc(&out));
}

int64_t jc_mt_wrap(int64_t mt) { return mh_mt_wrap_unwrap(mt, 1); }
int64_t jc_mt_unwrap(int64_t mt) { return mh_mt_wrap_unwrap(mt, 0); }
int64_t jc_mt_erase(int64_t mt) {
  MhSig sig;
  if (!mh_parse_sig_desc(mh_type_obj_desc(mt), &sig)) mh_illegal_arg("bad MethodType");
  MhSig out;
  memset(&out, 0, sizeof out);
  out.ret = mh_is_ref_desc(sig.ret) ? mh_strdup("Ljava/lang/Object;") : mh_strdup(sig.ret);
  out.nparams = sig.nparams;
  for (int i = 0; i < sig.nparams; i++)
    out.params[i] = mh_is_ref_desc(sig.params[i]) ? mh_strdup("Ljava/lang/Object;") : mh_strdup(sig.params[i]);
  return mh_make_type_obj(mh_build_desc(&out));
}

int64_t jc_mt_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return strcmp(mh_type_obj_desc(a), mh_type_obj_desc(b)) == 0;
}

int64_t jc_mt_hashCode(int64_t mt) {
  const char *d = mh_type_obj_desc(mt);
  uint64_t h = 1469598103934665603ULL;
  for (const unsigned char *p = (const unsigned char *)d; *p; p++) {
    h ^= *p;
    h *= 1099511628211ULL;
  }
  return (int32_t)h;
}
int64_t jc_mt_descriptor(int64_t mt) { return jc_mt_to_desc(mt); }

/* --------------------------------------------------------------- CallSite */

static MhCallSite *mh_callsite_state(int64_t site) {
  if (site == 0) jc_throw_null();
  MhCallSite *cs = *(MhCallSite **)((char *)(intptr_t)site + 8);
  if (cs == NULL) jc_throw_null();
  return cs;
}

static int64_t mh_callsite_init(int64_t site, int32_t kind, int64_t type_obj, int64_t target) {
  if (site == 0) jc_throw_null();
  if (kind == 0 && target == 0) jc_throw_null();
  const char *td = NULL;
  if (type_obj != 0) td = mh_type_obj_desc(type_obj);
  else if (target != 0) {
    MhState *tst = mh_handle_state(target);
    char *d = mh_sig_desc_of(&tst->sig);
    td = d;
  }
  if (td == NULL) mh_illegal_arg("missing call site type");
  if (target != 0 && type_obj != 0) {
    MhState *tst = mh_handle_state(target);
    char *hd = mh_sig_desc_of(&tst->sig);
    if (!mh_desc_equal(hd, td)) mh_wrong_type("call site target type mismatch");
  }
  MhCallSite *cs = (MhCallSite *)GC_MALLOC(sizeof(MhCallSite));
  cs->kind = kind;
  cs->target = target;
  cs->type_desc = mh_strdup(td);
  *(MhCallSite **)((char *)(intptr_t)site + 8) = cs;
  return 0;
}

int64_t jc_callsite_init_const(int64_t site, int64_t target) {
  return mh_callsite_init(site, 0, 0, target);
}
int64_t jc_callsite_init_const_type(int64_t site, int64_t type, int64_t target) {
  return mh_callsite_init(site, 0, type, target);
}
int64_t jc_callsite_init_mutable_type(int64_t site, int64_t type) {
  return mh_callsite_init(site, 1, type, 0);
}
int64_t jc_callsite_init_mutable_target(int64_t site, int64_t target) {
  return mh_callsite_init(site, 1, 0, target);
}
int64_t jc_callsite_init_volatile_type(int64_t site, int64_t type) {
  return mh_callsite_init(site, 2, type, 0);
}
int64_t jc_callsite_init_volatile_target(int64_t site, int64_t target) {
  return mh_callsite_init(site, 2, 0, target);
}

int64_t jc_callsite_type(int64_t site) {
  MhCallSite *cs = mh_callsite_state(site);
  return mh_make_type_obj(cs->type_desc);
}

int64_t jc_callsite_get_target(int64_t site) {
  MhCallSite *cs = mh_callsite_state(site);
  if (cs->kind == 2) return __atomic_load_n(&cs->target, __ATOMIC_SEQ_CST);
  return cs->target;
}

int64_t jc_callsite_set_target(int64_t site, int64_t target) {
  MhCallSite *cs = mh_callsite_state(site);
  if (cs->kind == 0)
    mh_throw("java/lang/UnsupportedOperationException", "ConstantCallSite is immutable");
  if (target == 0) jc_throw_null();
  MhState *tst = mh_handle_state(target);
  char *td = mh_sig_desc_of(&tst->sig);
  if (!mh_desc_equal(td, cs->type_desc))
    mh_wrong_type("call site target type mismatch");
  if (cs->kind == 2) __atomic_store_n(&cs->target, target, __ATOMIC_SEQ_CST);
  else cs->target = target;
  return 0;
}

int64_t jc_callsite_dynamic_invoker(int64_t site) {
  MhCallSite *cs = mh_callsite_state(site);
  if (cs->kind == 0 && cs->target != 0) return cs->target;
  MhSig sig;
  if (!mh_parse_sig_desc(cs->type_desc, &sig)) mh_wrong_type("bad call site type");
  int64_t h = mh_new_handle(&sig);
  MhState *st = mh_handle_state(h);
  st->op = MH_OP_CALLSITE;
  st->callsite = site;
  st->invoker_desc = mh_strdup(cs->type_desc);
  return h;
}

void jc_callsite_sync_all(int64_t sites) {
  (void)sites;
}

static int64_t g_mh_lambda_seq;

/* Uniform bridge for runtime-materialized lambda SAM methods. Compiled code
 * invokes this through the class's itable with the same i64 argument ABI as
 * other runtime callback functions. */
static int64_t jc_lambda_bridge(int64_t self, int64_t a0, int64_t a1, int64_t a2,
                                int64_t a3, int64_t a4, int64_t a5, int64_t a6,
                                int64_t a7, int64_t a8, int64_t a9, int64_t a10,
                                int64_t a11, int64_t a12, int64_t a13, int64_t a14,
                                int64_t a15) {
  if (self == 0) jc_throw_null();
  MhLambdaSite *site = *(MhLambdaSite **)((char *)(intptr_t)self + 8);
  if (site == NULL) jc_throw_null();
  int64_t sam_args[MH_MAX_PARAMS] = {a0, a1, a2, a3, a4, a5, a6, a7,
                                     a8, a9, a10, a11, a12, a13, a14, a15};
  int64_t cargs[MH_MAX_PARAMS];
  int n = 0;
  for (int32_t i = 0; i < site->cap_count && n < MH_MAX_PARAMS; i++)
    cargs[n++] = *(int64_t *)((char *)(intptr_t)self + 16 + (size_t)i * 8);
  for (int32_t i = 0; i < site->sam_count && n < MH_MAX_PARAMS; i++)
    cargs[n++] = sam_args[i];
  int64_t res = mh_invoke_with_desc(site->impl, site->call_desc, cargs, n, 0);
  if (site->call_ret != NULL && site->sam_ret != NULL &&
      !mh_desc_equal(site->call_ret, site->sam_ret))
    res = mh_convert_type_mode(site->call_ret, site->sam_ret, res, 0);
  return res;
}

int64_t jc_lambda_metafactory(int64_t lookup, int64_t invoked_name, int64_t invoked_type,
                              int64_t sam_type, int64_t impl, int64_t instantiated_type) {
  if (invoked_name == 0 || invoked_type == 0 || sam_type == 0 || impl == 0)
    jc_throw_null();
  MhState *impl_st = mh_handle_state(impl);
  (void)impl_st;
  char *name = mh_to_utf8(invoked_name);
  if (name == NULL) name = mh_strdup("");
  const char *idesc = mh_type_obj_desc(invoked_type);
  const char *sdesc = mh_type_obj_desc(sam_type);
  MhSig isig, ssig, tsig;
  if (!mh_parse_sig_desc(idesc, &isig) || !mh_parse_sig_desc(sdesc, &ssig))
    mh_illegal_arg("invalid LambdaMetafactory method type");
  int have_inst = 0;
  memset(&tsig, 0, sizeof tsig);
  if (instantiated_type != 0) {
    const char *tdesc = mh_type_obj_desc(instantiated_type);
    if (tdesc != NULL && mh_parse_sig_desc(tdesc, &tsig) &&
        tsig.nparams == ssig.nparams) {
      have_inst = 1;
    }
  }
  if (!mh_is_ref_desc(isig.ret) || isig.ret[0] != 'L')
    mh_illegal_arg("lambda call site must return an interface");
  jc_class *iface = mh_class_of_desc(isig.ret);
  if (iface == NULL) mh_illegal_arg("unknown lambda functional interface");
  int32_t cap_count = isig.nparams;
  int32_t sam_count = ssig.nparams;
  if (cap_count + sam_count > MH_MAX_PARAMS)
    mh_illegal_arg("too many lambda parameters");
  MhSig call_sig;
  memset(&call_sig, 0, sizeof call_sig);
  int ci = 0;
  for (int32_t i = 0; i < cap_count; i++) call_sig.params[ci++] = isig.params[i];
  for (int32_t i = 0; i < sam_count; i++)
    call_sig.params[ci++] = have_inst ? tsig.params[i] : ssig.params[i];
  call_sig.nparams = ci;
  call_sig.ret = mh_strdup(have_inst ? tsig.ret : ssig.ret);
  char *call_desc = mh_build_desc(&call_sig);

  MhLambdaSite *site = (MhLambdaSite *)GC_MALLOC(sizeof(MhLambdaSite));
  memset(site, 0, sizeof *site);
  site->iface = iface;
  site->name = mh_strdup(name);
  site->sam_desc = mh_strdup(sdesc);
  site->call_desc = call_desc;
  site->call_ret = mh_strdup(have_inst ? tsig.ret : ssig.ret);
  site->sam_ret = mh_strdup(ssig.ret);
  site->cap_count = cap_count;
  site->sam_count = sam_count;
  site->impl = impl;

  char cname[128];
  int64_t seq = __atomic_add_fetch(&g_mh_lambda_seq, 1, __ATOMIC_RELAXED);
  snprintf(cname, sizeof cname, "jc/Lambda$%lld", (long long)seq);
  jc_class *k = (jc_class *)GC_MALLOC(sizeof(jc_class));
  memset(k, 0, sizeof *k);
  jc_class_ptr_register(k);
  k->name = mh_strdup(cname);
  k->super = jc_class_for_name("java/lang/Object");
  k->kind = JC_KIND_OBJECT;
  k->size = 16 + cap_count * 8;
  k->access_flags = 0x0001 | 0x1000;
  uint64_t chash = 1469598103934665603ULL;
  for (const unsigned char *cp = (const unsigned char *)cname; *cp; cp++) {
    chash ^= *cp;
    chash *= 1099511628211ULL;
  }
  k->class_hash = chash;
  jc_class **iface_arr = (jc_class **)GC_MALLOC(sizeof(jc_class *));
  iface_arr[0] = iface;
  k->interfaces = (const jc_class *const *)iface_arr;
  k->interfaces_count = 1;
  jc_iface_method *im = (jc_iface_method *)GC_MALLOC(sizeof(jc_iface_method));
  im->name = mh_strdup(name);
  im->desc = mh_strdup(sdesc);
  im->fn = (void *)(intptr_t)jc_lambda_bridge;
  jc_iface_map *maps = (jc_iface_map *)GC_MALLOC(sizeof(jc_iface_map));
  maps[0].iface = iface;
  maps[0].count = 1;
  maps[0].methods = im;
  k->ifaces = maps;
  k->iface_count = 1;
  site->cls = k;

  int64_t loader = 0;
  if (lookup != 0) {
    MhLookup *lk = mh_lookup_state(lookup);
    if (lk->cls != NULL)
      loader = jc_class_get_classloader((int64_t)(intptr_t)lk->cls);
  }
  jc_class_register_runtime(k, loader);

  int64_t target = mh_new_handle(&isig);
  MhState *st = mh_handle_state(target);
  st->op = MH_OP_LAMBDA_FACTORY;
  st->lambda_site = site;

  int64_t cs_obj = mh_alloc_object("java/lang/invoke/ConstantCallSite");
  mh_callsite_init(cs_obj, 0, 0, target);
  return cs_obj;
}

static const char *mh_class_simple_name(const char *name) {
  if (name == NULL) return "";
  const char *slash = strrchr(name, '/');
  const char *base = slash != NULL ? slash + 1 : name;
  const char *dollar = strrchr(base, '$');
  return dollar != NULL && dollar[1] != 0 ? dollar + 1 : base;
}

int64_t jc_invoke_object_toString(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return 0;
  const char *n = k->name;
  if (strcmp(n, "java/lang/invoke/MethodType") == 0) return jc_mt_toString(o);
  if (strcmp(n, "java/lang/invoke/MethodHandle") == 0) return jc_mh_toString(o);
  if (strcmp(n, "java/lang/invoke/MethodHandles$Lookup") == 0) return jc_mh_lookup_toString(o);
  if (strcmp(n, "java/lang/invoke/MethodHandleInfo") == 0) return jc_mh_info_to_string(o);
  if (strcmp(n, "java/lang/invoke/VarHandle") == 0) return jc_varhandle_to_string(o);
  if (strcmp(n, "java/nio/ByteOrder") == 0) return jc_byteorder_toString(o);
  if (strncmp(n, "java/lang/foreign/", 18) == 0) {
    if (strstr(n, "MemorySegment$Scope") != NULL) return jc_ffm_scope_to_string(o);
    if (strstr(n, "MemorySegment") != NULL) return jc_ffm_seg_to_string(o);
    if (strstr(n, "Layout") != NULL) return jc_ffm_layout_to_string(o);
  }
  if (strcmp(n, "java/lang/invoke/CallSite") == 0 ||
      strcmp(n, "java/lang/invoke/ConstantCallSite") == 0 ||
      strcmp(n, "java/lang/invoke/MutableCallSite") == 0 ||
      strcmp(n, "java/lang/invoke/VolatileCallSite") == 0) {
    char buf[256];
    const char *cls = mh_class_simple_name(k != NULL ? k->name : NULL);
    snprintf(buf, sizeof buf, "%s@%x", cls != NULL ? cls : "CallSite", (unsigned)jc_obj_hashCode(o));
    return jc_string_from_utf8(buf, (int32_t)strlen(buf));
  }
  return 0;
}
