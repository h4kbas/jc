/* java.io ObjectOutputStream / ObjectInputStream and ObjectStreamClass.
 *
 * jc uses its own compact object-graph wire format (not HotSpot's wire
 * protocol); class descriptors still carry the class name, serialVersionUID
 * and serializable field list, and handle sharing, cycles, enums, arrays,
 * collections and custom writeObject/readObject hooks are supported.
 */
#include "jc.h"
#include "jc_big.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SER_MAGIC 0x4A435354u /* "JCST" */
#define SER_VERSION 1

enum {
  TAG_NULL = 0,
  TAG_REF = 1,
  TAG_STRING = 2,
  TAG_ARRAY = 3,
  TAG_OBJECT = 4,
  TAG_ENUM = 5,
  TAG_BOXED = 6,
  TAG_DATE = 7,
  TAG_BIGINT = 8,
  TAG_BIGDEC = 9,
  TAG_LIST = 10,
  TAG_MAP = 11,
  TAG_SET = 12,
  TAG_CUSTOM_START = 13,
  TAG_CUSTOM_END = 14,
  TAG_DEFAULT_START = 15,
  TAG_RESET = 16,
  TAG_PUB_BOOL = 20,
  TAG_PUB_BYTE = 21,
  TAG_PUB_SHORT = 22,
  TAG_PUB_CHAR = 23,
  TAG_PUB_INT = 24,
  TAG_PUB_LONG = 25,
  TAG_PUB_FLOAT = 26,
  TAG_PUB_DOUBLE = 27,
  TAG_PUB_UTF = 28,
  TAG_PUB_BYTES = 29,
  TAG_PUB_CHARS = 30
};

#define SER_FLAG_SERIALIZABLE 1
#define SER_FLAG_EXTERNALIZABLE 2
#define SER_FLAG_ENUM 4
#define SER_FLAG_RECORD 8
#define SER_FLAG_SUID_FIELD 16

#define CD_FLAG_CUSTOM 1
#define CD_FLAG_EXTERNAL 2
#define CD_FLAG_BUILTIN 4

static const jc_serial_class *g_ser_classes;
static int32_t g_ser_count;

void jc_register_serialization(const jc_serial_class *classes, int32_t count) {
  g_ser_classes = classes;
  g_ser_count = count;
}

static const jc_serial_class *ser_info(jc_class *k) {
  if (k == NULL) return NULL;
  for (int32_t i = 0; i < g_ser_count; i++) {
    if (g_ser_classes[i].cls == k) return &g_ser_classes[i];
  }
  return NULL;
}

static void ser_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  jc_throw_class(k, msg ? msg : "");
}

static void ser_throw_io(const char *msg) { ser_throw("java/io/IOException", msg); }

/* ---------------------------------------------------------- class helpers */

static int class_is_enum(jc_class *k) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (strcmp(c->name, "java/lang/Enum") == 0) return 1;
  }
  return 0;
}

enum ser_special {
  SP_NONE = 0,
  SP_STRING,
  SP_BOXED,
  SP_DATE,
  SP_BIGINT,
  SP_BIGDEC,
  SP_LIST,
  SP_MAP,
  SP_SET
};

static int is_boxed_class(jc_class *k) {
  if (k == NULL) return 0;
  const char *n = k->name;
  return strcmp(n, "java/lang/Integer") == 0 || strcmp(n, "java/lang/Long") == 0 ||
         strcmp(n, "java/lang/Short") == 0 || strcmp(n, "java/lang/Byte") == 0 ||
         strcmp(n, "java/lang/Float") == 0 || strcmp(n, "java/lang/Double") == 0 ||
         strcmp(n, "java/lang/Boolean") == 0 || strcmp(n, "java/lang/Character") == 0;
}

static enum ser_special special_of(jc_class *k) {
  if (k == NULL) return SP_NONE;
  const char *n = k->name;
  if (strcmp(n, "java/lang/String") == 0) return SP_STRING;
  if (is_boxed_class(k)) return SP_BOXED;
  if (strcmp(n, "java/util/Date") == 0) return SP_DATE;
  if (strcmp(n, "java/math/BigInteger") == 0) return SP_BIGINT;
  if (strcmp(n, "java/math/BigDecimal") == 0) return SP_BIGDEC;
  if (strcmp(n, "java/util/ArrayList") == 0 || strcmp(n, "java/util/LinkedList") == 0)
    return SP_LIST;
  if (strcmp(n, "java/util/HashMap") == 0 || strcmp(n, "java/util/LinkedHashMap") == 0 ||
      strcmp(n, "java/util/IdentityHashMap") == 0)
    return SP_MAP;
  if (strcmp(n, "java/util/HashSet") == 0 || strcmp(n, "java/util/LinkedHashSet") == 0)
    return SP_SET;
  return SP_NONE;
}

static int class_is_serializable(jc_class *k) {
  if (k == NULL) return 0;
  if (k->kind == JC_KIND_ARRAY) return 1;
  if (class_is_enum(k)) return 1;
  if (special_of(k) != SP_NONE) return 1;
  if (strcmp(k->name, "java/io/ObjectStreamClass") == 0) return 1;
  const jc_serial_class *si = ser_info(k);
  if (si != NULL) return (si->flags & SER_FLAG_SERIALIZABLE) != 0;
  return 0;
}

static int64_t builtin_uid(const char *n) {
  if (strcmp(n, "java/lang/String") == 0) return -6849794470754667710LL;
  if (strcmp(n, "java/lang/Integer") == 0) return 1360826667806852920LL;
  if (strcmp(n, "java/lang/Long") == 0) return 4290774380558885855LL;
  if (strcmp(n, "java/lang/Short") == 0) return 7515723908773894738LL;
  if (strcmp(n, "java/lang/Byte") == 0) return -7183698231559129828LL;
  if (strcmp(n, "java/lang/Character") == 0) return 3786198910865385080LL;
  if (strcmp(n, "java/lang/Boolean") == 0) return -3665804199014368530LL;
  if (strcmp(n, "java/lang/Float") == 0) return -2671257302660747028LL;
  if (strcmp(n, "java/lang/Double") == 0) return -9172774392245257468LL;
  if (strcmp(n, "java/lang/Number") == 0) return -8742448824652078965LL;
  if (strcmp(n, "java/util/Date") == 0) return 7523967970034938905LL;
  if (strcmp(n, "java/util/ArrayList") == 0) return 8683452581122892189LL;
  if (strcmp(n, "java/util/LinkedList") == 0) return 876323262645176354LL;
  if (strcmp(n, "java/util/HashMap") == 0) return 362498820763181265LL;
  if (strcmp(n, "java/util/LinkedHashMap") == 0) return 3801124242820219131LL;
  if (strcmp(n, "java/util/IdentityHashMap") == 0) return 8188218128353913216LL;
  if (strcmp(n, "java/util/HashSet") == 0) return -5024744406713321676LL;
  if (strcmp(n, "java/util/LinkedHashSet") == 0) return -2851667679971038690LL;
  if (strcmp(n, "java/math/BigInteger") == 0) return -8287574255936472291LL;
  if (strcmp(n, "java/math/BigDecimal") == 0) return 6108874887143696463LL;
  if (strcmp(n, "java/io/ObjectStreamClass") == 0) return -6120832682080437368LL;
  return 0;
}

static int64_t serial_uid_of(jc_class *k) {
  if (k == NULL) return 0;
  if (class_is_enum(k)) return 0;
  const jc_serial_class *si = ser_info(k);
  if (si != NULL) {
    if ((si->flags & SER_FLAG_SUID_FIELD) != 0) {
      int64_t v = 0;
      if (jc_reflect_static_field_value(k, "serialVersionUID", "J", &v)) return v;
    }
    return si->suid;
  }
  if (special_of(k) != SP_NONE) return builtin_uid(k->name);
  return 0;
}

static int32_t class_is_externalizable(jc_class *k) {
  const jc_serial_class *si = ser_info(k);
  return si != NULL && (si->flags & SER_FLAG_EXTERNALIZABLE) != 0;
}

static const char *utf8_dup_cstr(int64_t str) {
  if (str == 0) return "";
  jc_string *s = (jc_string *)(intptr_t)str;
  char *out = (char *)GC_MALLOC((size_t)s->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s->length) {
      uint32_t d = s->chars[i + 1];
      if (d >= 0xDC00 && d <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
        i++;
      }
    }
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xF0 | (c >> 18));
      out[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = '\0';
  return out;
}

static int64_t str_from_cstr(const char *s) {
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

/* --------------------------------------------------------------- writer */

typedef struct jc_oser {
  int64_t self;
  int64_t out;
  int32_t closed;
  int32_t depth;
  uint8_t *buf;
  int32_t blen;
  int32_t bcap;
  int64_t *handles;
  int32_t hcount;
  int32_t hcap;
  jc_class *cur_cls;
  int64_t cur_obj;
  int32_t cur_active;
  int32_t in_replace;
  int32_t replace_enabled;
} jc_oser;

static jc_oser *oser_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_oser *w = *(jc_oser **)((char *)(intptr_t)o + 8);
  if (w == NULL) ser_throw_io("stream not initialized");
  if (w->closed) ser_throw_io("stream closed");
  return w;
}

static void w_ensure(jc_oser *w, int32_t extra) {
  if (w->blen + extra <= w->bcap) return;
  int32_t cap = w->bcap ? w->bcap : 256;
  while (cap < w->blen + extra) cap *= 2;
  uint8_t *nb = (uint8_t *)GC_MALLOC((size_t)cap);
  if (w->blen > 0) memcpy(nb, w->buf, (size_t)w->blen);
  w->buf = nb;
  w->bcap = cap;
}

static void w_raw(jc_oser *w, const void *p, int32_t n) {
  if (n <= 0) return;
  w_ensure(w, n);
  memcpy(w->buf + w->blen, p, (size_t)n);
  w->blen += n;
}

static void w_u8(jc_oser *w, uint32_t v) { uint8_t b = (uint8_t)v; w_raw(w, &b, 1); }
static void w_u16(jc_oser *w, uint32_t v) {
  uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
  w_raw(w, b, 2);
}
static void w_i32(jc_oser *w, int32_t v) {
  uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  w_raw(w, b, 4);
}
static void w_i64(jc_oser *w, int64_t v) {
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)((uint64_t)v >> (56 - 8 * i));
  w_raw(w, b, 8);
}

static void w_cstr(jc_oser *w, const char *s) {
  int32_t n = (int32_t)strlen(s);
  w_i32(w, n);
  w_raw(w, s, n);
}

static void w_jstr(jc_oser *w, int64_t str) {
  if (str == 0) {
    w_i32(w, -1);
    return;
  }
  jc_string *s = (jc_string *)(intptr_t)str;
  w_i32(w, s->length);
  for (int32_t i = 0; i < s->length; i++) w_u16(w, s->chars[i]);
}

static void w_flushbuf(jc_oser *w) {
  if (w->blen > 0 && w->out != 0) {
    jc_stream_write_bytes(w->out, w->buf, w->blen);
    w->blen = 0;
  }
}

static int32_t w_handle_find(jc_oser *w, int64_t obj) {
  for (int32_t i = 0; i < w->hcount; i++) {
    if (w->handles[i] == obj) return i;
  }
  return -1;
}

static int32_t w_handle_add(jc_oser *w, int64_t obj) {
  if (w->hcount == w->hcap) {
    int32_t cap = w->hcap ? w->hcap * 2 : 32;
    int64_t *nh = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (w->hcount > 0) memcpy(nh, w->handles, sizeof(int64_t) * (size_t)w->hcount);
    w->handles = nh;
    w->hcap = cap;
  }
  w->handles[w->hcount] = obj;
  return w->hcount++;
}

static void w_clear_handles(jc_oser *w) { w->hcount = 0; }

static void write_object(jc_oser *w, int64_t obj, int32_t unshared);

static void w_prim_size_bytes(jc_oser *w, char t, const uint8_t *p) {
  switch (t) {
    case 'Z':
    case 'B':
      w_u8(w, p[0]);
      break;
    case 'C':
    case 'S':
      w_u16(w, ((uint32_t)p[0] << 8) | p[1]);
      break;
    case 'I':
    case 'F':
      w_i32(w, (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                         ((uint32_t)p[2] << 8) | p[3]));
      break;
    case 'J':
    case 'D': {
      uint64_t v = 0;
      for (int i = 0; i < 8; i++) v = (v << 8) | p[i];
      w_i64(w, (int64_t)v);
      break;
    }
  }
}

static void w_value_desc(jc_oser *w, const char *desc, int64_t raw) {
  char t = desc ? desc[0] : 'L';
  switch (t) {
    case 'Z': w_u8(w, raw != 0); break;
    case 'B': w_u8(w, (uint8_t)(int8_t)raw); break;
    case 'C': w_u16(w, (uint16_t)raw); break;
    case 'S': w_u16(w, (uint16_t)(int16_t)raw); break;
    case 'I': w_i32(w, (int32_t)raw); break;
    case 'J': w_i64(w, raw); break;
    case 'F': w_i32(w, (int32_t)(uint32_t)raw); break;
    case 'D': w_i64(w, raw); break;
    default: write_object(w, raw, 0); break;
  }
}

static void w_fields(jc_oser *w, int64_t obj, const jc_serial_class *si) {
  if (si == NULL || obj == 0) return;
  for (int32_t i = 0; i < si->fcount; i++) {
    const jc_serial_field *sf = &si->fields[i];
    int64_t raw = *(int64_t *)((char *)(intptr_t)obj + sf->offset);
    w_value_desc(w, sf->desc, raw);
  }
}

static void w_array(jc_oser *w, int64_t obj) {
  jc_array *a = (jc_array *)(intptr_t)obj;
  w_u8(w, TAG_ARRAY);
  int32_t h = w_handle_add(w, obj);
  w_i32(w, h);
  w_cstr(w, a->klass->name);
  w_i32(w, a->length);
  if (a->length <= 0) return;
  char t = a->klass->name[1];
  if (t == 'L' || t == '[') {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) write_object(w, slots[i], 0);
    return;
  }
  int32_t esz = a->elem_size;
  for (int32_t i = 0; i < a->length; i++) {
    w_prim_size_bytes(w, t, (const uint8_t *)a->data + (size_t)i * (size_t)esz);
  }
}

static void w_string_obj(jc_oser *w, int64_t obj) {
  jc_string *s = (jc_string *)(intptr_t)obj;
  w_u8(w, TAG_STRING);
  int32_t h = w_handle_add(w, obj);
  w_i32(w, h);
  w_i32(w, s->length);
  for (int32_t i = 0; i < s->length; i++) w_u16(w, s->chars[i]);
}

static void w_boxed(jc_oser *w, int64_t obj, jc_class *k) {
  w_u8(w, TAG_BOXED);
  int32_t h = w_handle_add(w, obj);
  w_i32(w, h);
  w_cstr(w, k->name);
  w_i64(w, *(int64_t *)((char *)(intptr_t)obj + 8));
}

static void w_enum(jc_oser *w, int64_t obj, jc_class *k) {
  jc_enum *en = (jc_enum *)(intptr_t)obj;
  w_u8(w, TAG_ENUM);
  int32_t h = w_handle_add(w, obj);
  w_i32(w, h);
  w_cstr(w, k->name);
  w_cstr(w, utf8_dup_cstr((int64_t)(intptr_t)en->name));
}

static void w_special_obj(jc_oser *w, int64_t obj, jc_class *k, enum ser_special sp) {
  switch (sp) {
    case SP_STRING:
      w_string_obj(w, obj);
      return;
    case SP_BOXED:
      w_boxed(w, obj, k);
      return;
    case SP_DATE: {
      w_u8(w, TAG_DATE);
      int32_t h = w_handle_add(w, obj);
      w_i32(w, h);
      w_i64(w, *(int64_t *)((char *)(intptr_t)obj + 8));
      return;
    }
    case SP_BIGINT:
    case SP_BIGDEC: {
      w_u8(w, sp == SP_BIGINT ? TAG_BIGINT : TAG_BIGDEC);
      int32_t h = w_handle_add(w, obj);
      w_i32(w, h);
      int64_t s = sp == SP_BIGINT ? jc_bigint_toString(obj) : jc_bigdec_toString(obj);
      w_jstr(w, s);
      return;
    }
    case SP_LIST: {
      jc_list *l = (jc_list *)(intptr_t)obj;
      w_u8(w, TAG_LIST);
      int32_t h = w_handle_add(w, obj);
      w_i32(w, h);
      w_cstr(w, k->name);
      w_i32(w, l->size);
      for (int32_t i = 0; i < l->size; i++) write_object(w, l->elems[i], 0);
      return;
    }
    case SP_MAP: {
      jc_map *m = (jc_map *)(intptr_t)obj;
      w_u8(w, TAG_MAP);
      int32_t h = w_handle_add(w, obj);
      w_i32(w, h);
      w_cstr(w, k->name);
      w_i32(w, m->size);
      for (int32_t i = 0; i < m->size; i++) {
        write_object(w, m->keys[i], 0);
        write_object(w, m->vals[i], 0);
      }
      return;
    }
    case SP_SET: {
      typedef struct { int32_t kind; int32_t idx; int64_t owner; } ser_iter;
      int64_t set_obj = obj;
      ser_iter *it = *(ser_iter **)((char *)(intptr_t)set_obj + 8);
      jc_map *m = it ? (jc_map *)(intptr_t)it->owner : NULL;
      w_u8(w, TAG_SET);
      int32_t h = w_handle_add(w, obj);
      w_i32(w, h);
      w_cstr(w, k->name);
      w_i32(w, m ? m->size : 0);
      if (m) {
        for (int32_t i = 0; i < m->size; i++) write_object(w, m->keys[i], 0);
      }
      return;
    }
    default:
      break;
  }
}

static void w_builtin_data(jc_oser *w, int64_t obj, jc_class *k, enum ser_special sp) {
  switch (sp) {
    case SP_LIST: {
      jc_list *l = (jc_list *)(intptr_t)obj;
      w_i32(w, l->size);
      for (int32_t i = 0; i < l->size; i++) write_object(w, l->elems[i], 0);
      return;
    }
    case SP_MAP: {
      jc_map *m = (jc_map *)(intptr_t)obj;
      w_i32(w, m->size);
      for (int32_t i = 0; i < m->size; i++) {
        write_object(w, m->keys[i], 0);
        write_object(w, m->vals[i], 0);
      }
      return;
    }
    case SP_SET: {
      typedef struct { int32_t kind; int32_t idx; int64_t owner; } ser_iter;
      ser_iter *it = *(ser_iter **)((char *)(intptr_t)obj + 8);
      jc_map *m = it ? (jc_map *)(intptr_t)it->owner : NULL;
      w_i32(w, m ? m->size : 0);
      if (m) {
        for (int32_t i = 0; i < m->size; i++) write_object(w, m->keys[i], 0);
      }
      return;
    }
    case SP_DATE:
    case SP_BOXED:
      w_i64(w, *(int64_t *)((char *)(intptr_t)obj + 8));
      return;
    case SP_BIGINT:
    case SP_BIGDEC: {
      int64_t s = sp == SP_BIGINT ? jc_bigint_toString(obj) : jc_bigdec_toString(obj);
      w_jstr(w, s);
      return;
    }
    case SP_STRING: {
      w_i32(w, ((jc_string *)(intptr_t)obj)->length);
      jc_string *s = (jc_string *)(intptr_t)obj;
      for (int32_t i = 0; i < s->length; i++) w_u16(w, s->chars[i]);
      return;
    }
    default:
      (void)k;
      return;
  }
}

static void w_object_data(jc_oser *w, int64_t obj, jc_class *k) {
  jc_class *chain[256];
  int32_t n = 0;
  for (jc_class *c = k; c != NULL && n < 256; c = c->super) {
    if (!class_is_serializable(c)) break;
    if (ser_info(c) == NULL && special_of(c) == SP_NONE) {
      /* A serializable hierarchy class we do not have metadata for. */
      break;
    }
    chain[n++] = c;
  }
  if (n == 0) {
    ser_throw("java/io/NotSerializableException", k->name);
    return;
  }
  /* reverse so superclass descriptors/data come first */
  for (int32_t i = 0; i < n / 2; i++) {
    jc_class *tmp = chain[i];
    chain[i] = chain[n - 1 - i];
    chain[n - 1 - i] = tmp;
  }
  w_u8(w, TAG_OBJECT);
  int32_t h = w_handle_add(w, obj);
  w_i32(w, h);
  w_i32(w, n);
  for (int32_t i = 0; i < n; i++) {
    jc_class *c = chain[i];
    const jc_serial_class *si = ser_info(c);
    enum ser_special bsp = si == NULL ? special_of(c) : SP_NONE;
    int32_t builtin = si == NULL && bsp != SP_NONE;
    int32_t ext = class_is_externalizable(c);
    int32_t custom = ext || jc_reflect_has_method(c, "writeObject", "(Ljava/io/ObjectOutputStream;)V", 0);
    w_cstr(w, c->name);
    w_i64(w, serial_uid_of(c));
    w_u8(w, (ext ? CD_FLAG_EXTERNAL : 0) | (custom && !ext ? CD_FLAG_CUSTOM : 0) |
                 (builtin ? CD_FLAG_BUILTIN : 0));
    int32_t fc = (si != NULL && !ext) ? si->fcount : 0;
    w_i32(w, fc);
    for (int32_t j = 0; j < fc; j++) {
      w_cstr(w, si->fields[j].name);
      w_cstr(w, si->fields[j].desc);
    }
  }
  for (int32_t i = 0; i < n; i++) {
    jc_class *c = chain[i];
    const jc_serial_class *si = ser_info(c);
    enum ser_special bsp = si == NULL ? special_of(c) : SP_NONE;
    int32_t builtin = si == NULL && bsp != SP_NONE;
    int32_t ext = class_is_externalizable(c);
    int32_t custom = ext || jc_reflect_has_method(c, "writeObject", "(Ljava/io/ObjectOutputStream;)V", 0);
    if (builtin) {
      w_u8(w, TAG_DEFAULT_START);
      w_builtin_data(w, obj, c, bsp);
    } else if (custom) {
      w_u8(w, TAG_CUSTOM_START);
      jc_class *old_cls = w->cur_cls;
      int64_t old_obj = w->cur_obj;
      int32_t old_active = w->cur_active;
      w->cur_cls = c;
      w->cur_obj = obj;
      w->cur_active = 1;
      int32_t ok;
      if (ext) {
        ok = jc_reflect_call_void1_on(c, obj, "writeExternal", "(Ljava/io/ObjectOutput;)V", w->self);
      } else {
        ok = jc_reflect_call_void1_on(c, obj, "writeObject", "(Ljava/io/ObjectOutputStream;)V", w->self);
      }
      w->cur_cls = old_cls;
      w->cur_obj = old_obj;
      w->cur_active = old_active;
      if (!ok) {
        ser_throw("java/io/NotSerializableException", c->name);
        return;
      }
      w_u8(w, TAG_CUSTOM_END);
    } else {
      w_u8(w, TAG_DEFAULT_START);
      w_fields(w, obj, si);
    }
  }
}

static void write_object(jc_oser *w, int64_t obj, int32_t unshared) {
  if (w->closed) ser_throw_io("stream closed");
  if (obj == 0) {
    w_u8(w, TAG_NULL);
    return;
  }
  int64_t cur = obj;
  if (!unshared) {
    for (int32_t guard = 0; guard < 100; guard++) {
      jc_class *rk = jc_class_of(cur);
      if (rk == NULL || class_is_enum(rk) || special_of(rk) != SP_NONE) break;
      int64_t rep = cur;
      if (!jc_reflect_call_obj0(rk, cur, "writeReplace", "()Ljava/lang/Object;", &rep)) break;
      if (rep == cur) break;
      cur = rep;
      if (cur == 0) {
        w_u8(w, TAG_NULL);
        return;
      }
    }
  }
  if (w->replace_enabled) {
    jc_class *sk = jc_class_of(w->self);
    int64_t rep = cur;
    if (sk != NULL &&
        jc_reflect_call_obj1_on(sk, w->self, "replaceObject",
                                "(Ljava/lang/Object;)Ljava/lang/Object;", cur, &rep)) {
      cur = rep;
      if (cur == 0) {
        w_u8(w, TAG_NULL);
        return;
      }
    }
  }
  if (!unshared) {
    int32_t h = w_handle_find(w, cur);
    if (h >= 0) {
      w_u8(w, TAG_REF);
      w_i32(w, h);
      return;
    }
  }
  jc_class *k = jc_class_of(cur);
  if (k == NULL) {
    w_u8(w, TAG_NULL);
    return;
  }
  if (k->kind == JC_KIND_ARRAY) {
    w_array(w, cur);
    return;
  }
  if (class_is_enum(k)) {
    w_enum(w, cur, k);
    return;
  }
  enum ser_special sp = special_of(k);
  if (sp != SP_NONE) {
    w_special_obj(w, cur, k, sp);
    return;
  }
  if (!class_is_serializable(k)) {
    ser_throw("java/io/NotSerializableException", k->name);
    return;
  }
  w_object_data(w, cur, k);
}
void jc_ser_write_init_null(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_oser *w = (jc_oser *)GC_MALLOC(sizeof(jc_oser));
  memset(w, 0, sizeof *w);
  w->self = o;
  *(jc_oser **)((char *)(intptr_t)o + 8) = w;
}

void jc_ser_write_init(int64_t o, int64_t out) {
  if (out == 0) jc_throw_null();
  jc_ser_write_init_null(o);
  jc_oser *w = *(jc_oser **)((char *)(intptr_t)o + 8);
  w->out = out;
  w_i32(w, (int32_t)SER_MAGIC);
  w_i32(w, SER_VERSION);
  w_flushbuf(w);
}

void jc_ser_write_object(int64_t o, int64_t obj) {
  jc_oser *w = oser_of(o);
  write_object(w, obj, 0);
  if (w->depth == 0) w_flushbuf(w);
}

void jc_ser_write_unshared(int64_t o, int64_t obj) {
  jc_oser *w = oser_of(o);
  write_object(w, obj, 1);
  if (w->depth == 0) w_flushbuf(w);
}

void jc_ser_write_default(int64_t o) {
  jc_oser *w = oser_of(o);
  if (!w->cur_active || w->cur_cls == NULL) {
    ser_throw("java/io/NotActiveException", "not in call to writeObject");
    return;
  }
  w_u8(w, TAG_DEFAULT_START);
  w_fields(w, w->cur_obj, ser_info(w->cur_cls));
}

void jc_ser_write_boolean(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_BOOL); w_u8(w, v != 0); w_flushbuf(w);
}
void jc_ser_write_byte(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_BYTE); w_u8(w, (uint8_t)v); w_flushbuf(w);
}
void jc_ser_write_short(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_SHORT); w_u16(w, (uint16_t)v); w_flushbuf(w);
}
void jc_ser_write_char(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_CHAR); w_u16(w, (uint16_t)v); w_flushbuf(w);
}
void jc_ser_write_int(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_INT); w_i32(w, v); w_flushbuf(w);
}
void jc_ser_write_long(int64_t o, int64_t v) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_LONG); w_i64(w, v); w_flushbuf(w);
}
void jc_ser_write_float(int64_t o, int64_t bits) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_FLOAT); w_i32(w, (int32_t)(uint32_t)bits); w_flushbuf(w);
}
void jc_ser_write_double(int64_t o, int64_t bits) {
  jc_oser *w = oser_of(o);
  w_u8(w, TAG_PUB_DOUBLE); w_i64(w, bits); w_flushbuf(w);
}

void jc_ser_write_utf(int64_t o, int64_t str) {
  jc_oser *w = oser_of(o);
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)s->length * 3 + 4);
  int32_t n = 2;
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c >= 1 && c <= 0x7F) {
      tmp[n++] = (uint8_t)c;
    } else if (c <= 0x7FF) {
      tmp[n++] = (uint8_t)(0xC0 | (c >> 6));
      tmp[n++] = (uint8_t)(0x80 | (c & 0x3F));
    } else {
      tmp[n++] = (uint8_t)(0xE0 | (c >> 12));
      tmp[n++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      tmp[n++] = (uint8_t)(0x80 | (c & 0x3F));
    }
  }
  if (n - 2 > 65535) {
    ser_throw("java/io/UTFDataFormatException", "encoded string too long");
    return;
  }
  tmp[0] = (uint8_t)((n - 2) >> 8);
  tmp[1] = (uint8_t)(n - 2);
  w_u8(w, TAG_PUB_UTF);
  w_raw(w, tmp, n);
  w_flushbuf(w);
}

void jc_ser_write_bytes(int64_t o, int64_t str) {
  jc_oser *w = oser_of(o);
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  w_u8(w, TAG_PUB_BYTES);
  w_i32(w, s->length);
  for (int32_t i = 0; i < s->length; i++) w_u8(w, (uint8_t)s->chars[i]);
  w_flushbuf(w);
}

void jc_ser_write_chars(int64_t o, int64_t str) {
  jc_oser *w = oser_of(o);
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  w_u8(w, TAG_PUB_CHARS);
  w_i32(w, s->length);
  for (int32_t i = 0; i < s->length; i++) w_u16(w, s->chars[i]);
  w_flushbuf(w);
}

void jc_ser_write_flush(int64_t o) {
  jc_oser *w = oser_of(o);
  w_flushbuf(w);
  if (w->out != 0) jc_os_flush(w->out);
}

void jc_ser_write_close(int64_t o) {
  if (o == 0) return;
  jc_oser *w = *(jc_oser **)((char *)(intptr_t)o + 8);
  if (w == NULL || w->closed) return;
  if (w->out != 0) {
    w_flushbuf(w);
    jc_os_close(w->out);
  }
  w->closed = 1;
}

void jc_ser_write_reset(int64_t o) {
  jc_oser *w = oser_of(o);
  w_clear_handles(w);
  w_u8(w, TAG_RESET);
  w_flushbuf(w);
}

void jc_ser_write_protocol(int64_t o, int32_t version) {
  (void)oser_of(o);
  if (version != 1 && version != 2) {
    ser_throw("java/lang/IllegalArgumentException", "unsupported protocol version");
  }
}

int32_t jc_ser_write_replace_enable(int64_t o, int32_t enable) {
  jc_oser *w = oser_of(o);
  int32_t old = w->replace_enabled;
  w->replace_enabled = enable != 0;
  return old;
}

/* --------------------------------------------------------------- reader */

typedef struct jc_iser {
  int64_t self;
  int64_t in;
  int32_t closed;
  uint8_t buf[4096];
  int32_t pos;
  int32_t len;
  int64_t *handles;
  int32_t hcount;
  int32_t hcap;
  struct jc_read_ctx *ctx;
  int32_t replace_enabled;
} jc_iser;

typedef struct ser_field_desc {
  char *name;
  char *desc;
} ser_field_desc;

typedef struct ser_class_desc {
  char *name;
  int64_t suid;
  uint8_t flags;
  int32_t fcount;
  ser_field_desc *fields;
  jc_class *local;
} ser_class_desc;

typedef struct jc_read_ctx {
  int64_t obj;
  int32_t count;
  ser_class_desc *descs;
  int32_t cur_index;
  struct jc_read_ctx *prev;
} jc_read_ctx;

static jc_iser *iser_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iser *r = *(jc_iser **)((char *)(intptr_t)o + 8);
  if (r == NULL) ser_throw_io("stream not initialized");
  if (r->closed) ser_throw_io("stream closed");
  return r;
}

static int32_t r_fill(jc_iser *r) {
  if (r->pos < r->len) return 1;
  if (r->in == 0) return 0;
  int32_t n = jc_stream_read_bytes(r->in, r->buf, (int32_t)sizeof r->buf);
  if (n <= 0) {
    r->len = 0;
    r->pos = 0;
    return 0;
  }
  r->pos = 0;
  r->len = n;
  return 1;
}

static void r_bytes(jc_iser *r, void *dst, int32_t n) {
  uint8_t *out = (uint8_t *)dst;
  int32_t got = 0;
  while (got < n) {
    if (!r_fill(r)) {
      ser_throw("java/io/EOFException", "unexpected end of stream");
      return;
    }
    int32_t avail = r->len - r->pos;
    int32_t take = n - got < avail ? n - got : avail;
    memcpy(out + got, r->buf + r->pos, (size_t)take);
    r->pos += take;
    got += take;
  }
}

static uint32_t r_u8(jc_iser *r) {
  uint8_t b = 0;
  r_bytes(r, &b, 1);
  return b;
}
static uint32_t r_u16(jc_iser *r) {
  uint8_t b[2];
  r_bytes(r, b, 2);
  return ((uint32_t)b[0] << 8) | b[1];
}
static int32_t r_i32(jc_iser *r) {
  uint8_t b[4];
  r_bytes(r, b, 4);
  return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                   ((uint32_t)b[2] << 8) | b[3]);
}
static int64_t r_i64(jc_iser *r) {
  uint8_t b[8];
  r_bytes(r, b, 8);
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | b[i];
  return (int64_t)v;
}

static char *r_cstr(jc_iser *r) {
  int32_t n = r_i32(r);
  if (n < 0 || n > (1 << 24)) {
    ser_throw("java/io/StreamCorruptedException", "bad string length");
    return NULL;
  }
  char *s = (char *)GC_MALLOC((size_t)n + 1);
  if (n > 0) r_bytes(r, s, n);
  s[n] = '\0';
  return s;
}

static int64_t r_jstr(jc_iser *r) {
  int32_t n = r_i32(r);
  if (n == -1) return 0;
  if (n < 0 || n > (1 << 28)) {
    ser_throw("java/io/StreamCorruptedException", "bad string length");
    return 0;
  }
  jc_class *k = jc_class_for_name("java/lang/String");
  if (k == NULL) {
    ser_throw("java/io/StreamCorruptedException", "java.lang.String not available");
    return 0;
  }
  jc_string *s = (jc_string *)jc_alloc(k);
  s->length = n;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) s->chars[i] = (uint16_t)r_u16(r);
  return (int64_t)(intptr_t)s;
}

static int32_t r_handle_get(jc_iser *r, int32_t h) {
  if (h < 0 || h >= r->hcount) {
    ser_throw("java/io/StreamCorruptedException", "invalid handle");
    return 0;
  }
  return (int32_t)r->handles[h];
}

static int64_t r_handle_obj(jc_iser *r, int32_t h) {
  if (h < 0 || h >= r->hcount) {
    ser_throw("java/io/StreamCorruptedException", "invalid handle");
    return 0;
  }
  if (r->handles[h] == -1) {
    ser_throw("java/io/InvalidObjectException",
              "cannot read back reference to unshared object");
    return 0;
  }
  return r->handles[h];
}

static void r_handle_set(jc_iser *r, int32_t h, int64_t obj) {
  if (h < 0) {
    ser_throw("java/io/StreamCorruptedException", "invalid handle");
    return;
  }
  if (h >= r->hcap) {
    int32_t cap = r->hcap ? r->hcap : 32;
    while (cap <= h) cap *= 2;
    int64_t *nh = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (r->hcount > 0) memcpy(nh, r->handles, sizeof(int64_t) * (size_t)r->hcount);
    r->handles = nh;
    r->hcap = cap;
  }
  r->handles[h] = obj;
  if (h >= r->hcount) r->hcount = h + 1;
}

static void r_handle_set_result(jc_iser *r, int32_t h, int64_t obj, int32_t unshared) {
  r_handle_set(r, h, unshared ? -1 : obj);
}

static void r_expect(jc_iser *r, uint32_t tag) {
  uint32_t got = r_u8(r);
  if (got != tag) {
    char msg[64];
    snprintf(msg, sizeof msg, "unexpected token %u (want %u)", got, tag);
    ser_throw("java/io/StreamCorruptedException", msg);
  }
}

static int32_t ser_local_field_offset(const jc_serial_class *si, const char *name,
                                      const char *desc, int32_t *out) {
  if (si == NULL) return 0;
  for (int32_t i = 0; i < si->fcount; i++) {
    if (strcmp(si->fields[i].name, name) == 0 &&
        (desc == NULL || strcmp(si->fields[i].desc, desc) == 0)) {
      *out = si->fields[i].offset;
      return 1;
    }
  }
  return 0;
}

static void store_field(int64_t obj, int32_t off, const char *desc, int64_t raw) {
  if (obj == 0) return;
  int64_t v = raw;
  switch (desc ? desc[0] : 'L') {
    case 'Z': v = raw != 0 ? 1 : 0; break;
    case 'B': v = (int64_t)(int8_t)raw; break;
    case 'S': v = (int64_t)(int16_t)raw; break;
    case 'C': v = (int64_t)(uint16_t)raw; break;
    case 'I': v = (int64_t)(int32_t)raw; break;
    case 'F': v = (int64_t)(uint32_t)raw; break;
    default: break;
  }
  *(int64_t *)((char *)(intptr_t)obj + off) = v;
}

static int64_t read_object(jc_iser *r, int32_t unshared);

static int64_t r_value_desc(jc_iser *r, const char *desc) {
  char t = desc ? desc[0] : 'L';
  switch (t) {
    case 'Z': return r_u8(r) != 0;
    case 'B': return (int64_t)(int8_t)r_u8(r);
    case 'C': return (int64_t)r_u16(r);
    case 'S': return (int64_t)(int16_t)r_u16(r);
    case 'I': return (int64_t)r_i32(r);
    case 'J': return r_i64(r);
    case 'F': return (int64_t)(uint32_t)r_i32(r);
    case 'D': return r_i64(r);
    default: return read_object(r, 0);
  }
}

static void r_fields_from(jc_iser *r, int64_t obj, ser_class_desc *d) {
  const jc_serial_class *si = ser_info(d->local);
  for (int32_t i = 0; i < d->fcount; i++) {
    const char *name = d->fields[i].name;
    const char *desc = d->fields[i].desc;
    int32_t off = 0;
    int32_t have = ser_local_field_offset(si, name, desc, &off);
    int64_t val = r_value_desc(r, desc);
    if (have) store_field(obj, off, desc, val);
  }
}

static int64_t r_read_array(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  char *name = r_cstr(r);
  int32_t len = r_i32(r);
  if (len < 0) {
    ser_throw("java/io/StreamCorruptedException", "negative array length");
    return 0;
  }
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", name);
    return 0;
  }
  char t = name[0] == '[' && name[1] != '\0' ? name[1] : 'L';
  int32_t esz = 8;
  if (t == 'Z' || t == 'B') esz = 1;
  else if (t == 'C' || t == 'S') esz = 2;
  else if (t == 'I' || t == 'F') esz = 4;
  jc_array *a = (jc_array *)jc_newarray(k, len, esz);
  int64_t obj = (int64_t)(intptr_t)a;
  r_handle_set_result(r, h, obj, unshared);
  if (len == 0) return obj;
  if (t == 'L' || t == '[') {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < len; i++) slots[i] = read_object(r, 0);
    return obj;
  }
  for (int32_t i = 0; i < len; i++) {
    uint8_t *p = (uint8_t *)a->data + (size_t)i * (size_t)esz;
    switch (t) {
      case 'Z':
      case 'B':
        p[0] = (uint8_t)r_u8(r);
        break;
      case 'C':
      case 'S': {
        uint32_t v = r_u16(r);
        p[0] = (uint8_t)(v >> 8);
        p[1] = (uint8_t)v;
        break;
      }
      case 'I':
      case 'F': {
        int32_t v = r_i32(r);
        p[0] = (uint8_t)((uint32_t)v >> 24);
        p[1] = (uint8_t)(v >> 16);
        p[2] = (uint8_t)(v >> 8);
        p[3] = (uint8_t)v;
        break;
      }
      case 'J':
      case 'D': {
        int64_t v = r_i64(r);
        for (int j = 0; j < 8; j++) p[j] = (uint8_t)((uint64_t)v >> (56 - 8 * j));
        break;
      }
    }
  }
  return obj;
}

static int64_t r_read_string(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  int32_t n = r_i32(r);
  if (n < 0) {
    ser_throw("java/io/StreamCorruptedException", "negative string length");
    return 0;
  }
  jc_class *k = jc_class_for_name("java/lang/String");
  jc_string *s = (jc_string *)jc_alloc(k);
  s->length = n;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) s->chars[i] = (uint16_t)r_u16(r);
  int64_t obj = (int64_t)(intptr_t)s;
  r_handle_set_result(r, h, obj, unshared);
  return obj;
}

static int64_t r_read_boxed(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  char *name = r_cstr(r);
  int64_t raw = r_i64(r);
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", name);
    return 0;
  }
  int64_t obj = jc_box(k, raw);
  r_handle_set_result(r, h, obj, unshared);
  return obj;
}

static int64_t r_read_enum(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  char *cname = r_cstr(r);
  char *ename = r_cstr(r);
  jc_class *k = jc_class_for_name(cname);
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", cname);
    return 0;
  }
  int64_t val = 0;
  if (!jc_reflect_static_field_value(k, ename, NULL, &val) || val == 0) {
    ser_throw("java/io/InvalidObjectException", "unknown enum constant");
    return 0;
  }
  r_handle_set_result(r, h, val, unshared);
  return val;
}

static int64_t r_read_date(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  int64_t millis = r_i64(r);
  jc_class *k = jc_class_for_name("java/util/Date");
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", "java.util.Date");
    return 0;
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  *(int64_t *)((char *)(intptr_t)obj + 8) = millis;
  r_handle_set_result(r, h, obj, unshared);
  return obj;
}

static int64_t r_read_big(jc_iser *r, int32_t is_dec, int32_t unshared) {
  int32_t h = r_i32(r);
  int64_t s = r_jstr(r);
  jc_class *k = jc_class_for_name(is_dec ? "java/math/BigDecimal" : "java/math/BigInteger");
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", is_dec ? "java.math.BigDecimal" : "java.math.BigInteger");
    return 0;
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  r_handle_set_result(r, h, obj, unshared);
  if (is_dec) jc_bigdec_init(obj, s);
  else jc_bigint_init(obj, s);
  return obj;
}

static int64_t r_read_list(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  char *name = r_cstr(r);
  int32_t n = r_i32(r);
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", name);
    return 0;
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  jc_list_init(obj);
  r_handle_set_result(r, h, obj, unshared);
  for (int32_t i = 0; i < n; i++) {
    int64_t v = read_object(r, 0);
    jc_list_add(obj, v);
  }
  return obj;
}

static int64_t r_read_map(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  char *name = r_cstr(r);
  int32_t n = r_i32(r);
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", name);
    return 0;
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  jc_map_init(obj);
  r_handle_set_result(r, h, obj, unshared);
  for (int32_t i = 0; i < n; i++) {
    int64_t key = read_object(r, 0);
    int64_t val = read_object(r, 0);
    jc_map_put(obj, key, val);
  }
  return obj;
}

static int64_t r_read_set(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  char *name = r_cstr(r);
  int32_t n = r_i32(r);
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    ser_throw("java/io/ClassNotFoundException", name);
    return 0;
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  jc_hashset_init(obj);
  r_handle_set_result(r, h, obj, unshared);
  for (int32_t i = 0; i < n; i++) {
    int64_t v = read_object(r, 0);
    jc_set_add(obj, v);
  }
  return obj;
}

static ser_class_desc r_read_desc(jc_iser *r) {
  ser_class_desc d;
  memset(&d, 0, sizeof d);
  d.name = r_cstr(r);
  d.suid = r_i64(r);
  d.flags = (uint8_t)r_u8(r);
  d.fcount = r_i32(r);
  if (d.fcount < 0 || d.fcount > 100000) {
    ser_throw("java/io/StreamCorruptedException", "bad field count");
    return d;
  }
  if (d.fcount > 0) {
    d.fields = (ser_field_desc *)GC_MALLOC(sizeof(ser_field_desc) * (size_t)d.fcount);
    for (int32_t i = 0; i < d.fcount; i++) {
      d.fields[i].name = r_cstr(r);
      d.fields[i].desc = r_cstr(r);
    }
  }
  return d;
}

static void r_read_builtin_data(jc_iser *r, int64_t obj, ser_class_desc *d) {
  switch (special_of(d->local)) {
    case SP_LIST: {
      jc_list_init(obj);
      int32_t n = r_i32(r);
      if (n < 0) {
        ser_throw("java/io/StreamCorruptedException", "bad collection size");
        return;
      }
      for (int32_t i = 0; i < n; i++) jc_list_add(obj, read_object(r, 0));
      return;
    }
    case SP_MAP: {
      jc_map_init(obj);
      int32_t n = r_i32(r);
      if (n < 0) {
        ser_throw("java/io/StreamCorruptedException", "bad collection size");
        return;
      }
      for (int32_t i = 0; i < n; i++) {
        int64_t key = read_object(r, 0);
        int64_t val = read_object(r, 0);
        jc_map_put(obj, key, val);
      }
      return;
    }
    case SP_SET: {
      jc_hashset_init(obj);
      int32_t n = r_i32(r);
      if (n < 0) {
        ser_throw("java/io/StreamCorruptedException", "bad collection size");
        return;
      }
      for (int32_t i = 0; i < n; i++) jc_set_add(obj, read_object(r, 0));
      return;
    }
    case SP_DATE:
    case SP_BOXED:
      *(int64_t *)((char *)(intptr_t)obj + 8) = r_i64(r);
      return;
    case SP_BIGINT:
    case SP_BIGDEC: {
      int64_t s = r_jstr(r);
      if (special_of(d->local) == SP_BIGDEC) jc_bigdec_init(obj, s);
      else jc_bigint_init(obj, s);
      return;
    }
    case SP_STRING: {
      int32_t n = r_i32(r);
      if (n < 0) {
        ser_throw("java/io/StreamCorruptedException", "bad string length");
        return;
      }
      jc_string *s = (jc_string *)(intptr_t)obj;
      s->length = n;
      s->hash = 0;
      s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(n > 0 ? n : 1));
      for (int32_t i = 0; i < n; i++) s->chars[i] = (uint16_t)r_u16(r);
      return;
    }
    default:
      return;
  }
}

static int64_t r_read_object_data(jc_iser *r, int32_t unshared) {
  int32_t h = r_i32(r);
  int32_t count = r_i32(r);
  if (count <= 0 || count > 256) {
    ser_throw("java/io/StreamCorruptedException", "bad class descriptor count");
    return 0;
  }
  ser_class_desc *descs = (ser_class_desc *)GC_MALLOC(sizeof(ser_class_desc) * (size_t)count);
  for (int32_t i = 0; i < count; i++) descs[i] = r_read_desc(r);
  for (int32_t i = 0; i < count; i++) {
    jc_class *local = jc_class_for_name(descs[i].name);
    if (local == NULL) {
      ser_throw("java/io/ClassNotFoundException", descs[i].name);
      return 0;
    }
    descs[i].local = local;
    if (serial_uid_of(local) != descs[i].suid) {
      char msg[256];
      snprintf(msg, sizeof msg, "%s: stream serialVersionUID = %lld, local = %lld",
               descs[i].name, (long long)descs[i].suid, (long long)serial_uid_of(local));
      ser_throw("java/io/InvalidClassException", msg);
      return 0;
    }
  }
  ser_class_desc *most = &descs[count - 1];
  int64_t obj = 0;
  if ((most->flags & CD_FLAG_EXTERNAL) != 0) {
    if (!jc_reflect_new_instance_noarg(most->local, &obj)) {
      ser_throw("java/io/InvalidClassException", "no valid constructor");
      return 0;
    }
  } else {
    obj = (int64_t)(intptr_t)jc_alloc(most->local);
    jc_class *super_ns = descs[0].local != NULL ? descs[0].local->super : NULL;
    if (super_ns != NULL && strcmp(super_ns->name, "java/lang/Object") != 0) {
      if (!jc_reflect_call_ctor_noarg_on(super_ns, obj)) {
        ser_throw("java/io/InvalidClassException", "no valid constructor");
        return 0;
      }
    }
  }
  r_handle_set_result(r, h, obj, unshared);
  jc_read_ctx ctx;
  ctx.obj = obj;
  ctx.count = count;
  ctx.descs = descs;
  ctx.cur_index = 0;
  ctx.prev = r->ctx;
  r->ctx = &ctx;
  for (int32_t i = 0; i < count; i++) {
    ser_class_desc *d = &descs[i];
    ctx.cur_index = i;
    if ((d->flags & CD_FLAG_BUILTIN) != 0) {
      r_expect(r, TAG_DEFAULT_START);
      r_read_builtin_data(r, obj, d);
    } else if ((d->flags & (CD_FLAG_CUSTOM | CD_FLAG_EXTERNAL)) != 0) {
      r_expect(r, TAG_CUSTOM_START);
      int32_t ok;
      if ((d->flags & CD_FLAG_EXTERNAL) != 0) {
        ok = jc_reflect_call_void1_on(d->local, obj, "readExternal",
                                      "(Ljava/io/ObjectInput;)V", r->self);
      } else {
        ok = jc_reflect_call_void1_on(d->local, obj, "readObject",
                                      "(Ljava/io/ObjectInputStream;)V", r->self);
      }
      (void)ok;
      r_expect(r, TAG_CUSTOM_END);
    } else {
      r_expect(r, TAG_DEFAULT_START);
      r_fields_from(r, obj, d);
    }
  }
  r->ctx = ctx.prev;
  int64_t resolved = obj;
  int64_t rv = 0;
  if (jc_reflect_call_obj0(most->local, obj, "readResolve", "()Ljava/lang/Object;", &rv)) {
    resolved = rv;
    if (!unshared) r_handle_set(r, h, resolved);
  }
  return resolved;
}

static int64_t resolve_object(jc_iser *r, int64_t obj) {
  if (obj == 0 || !r->replace_enabled) return obj;
  jc_class *sk = jc_class_of(r->self);
  int64_t rep = obj;
  if (sk != NULL &&
      jc_reflect_call_obj1_on(sk, r->self, "resolveObject",
                              "(Ljava/lang/Object;)Ljava/lang/Object;", obj, &rep)) {
    if (rep != obj) {
      for (int32_t i = 0; i < r->hcount; i++) {
        if (r->handles[i] == obj) r->handles[i] = rep;
      }
      return rep;
    }
  }
  return obj;
}

static int64_t read_object(jc_iser *r, int32_t unshared) {
  if (r->closed) ser_throw_io("stream closed");
  int64_t obj = 0;
  for (;;) {
    uint32_t tag = r_u8(r);
    switch (tag) {
      case TAG_NULL:
        return 0;
      case TAG_RESET:
        r->hcount = 0;
        continue;
      case TAG_REF: {
        if (unshared) {
          ser_throw("java/io/InvalidObjectException",
                    "cannot read back reference as unshared");
          return 0;
        }
        int32_t h = r_i32(r);
        return r_handle_obj(r, h);
      }
      case TAG_STRING:
        obj = r_read_string(r, unshared);
        break;
      case TAG_ARRAY:
        obj = r_read_array(r, unshared);
        break;
      case TAG_OBJECT:
        obj = r_read_object_data(r, unshared);
        break;
      case TAG_ENUM:
        obj = r_read_enum(r, unshared);
        break;
      case TAG_BOXED:
        obj = r_read_boxed(r, unshared);
        break;
      case TAG_DATE:
        obj = r_read_date(r, unshared);
        break;
      case TAG_BIGINT:
        obj = r_read_big(r, 0, unshared);
        break;
      case TAG_BIGDEC:
        obj = r_read_big(r, 1, unshared);
        break;
      case TAG_LIST:
        obj = r_read_list(r, unshared);
        break;
      case TAG_MAP:
        obj = r_read_map(r, unshared);
        break;
      case TAG_SET:
        obj = r_read_set(r, unshared);
        break;
      default: {
        char msg[64];
        snprintf(msg, sizeof msg, "unknown token %u", tag);
        ser_throw("java/io/StreamCorruptedException", msg);
        return 0;
      }
    }
    break;
  }
  return resolve_object(r, obj);
}
void jc_ser_read_init_null(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iser *r = (jc_iser *)GC_MALLOC(sizeof(jc_iser));
  memset(r, 0, sizeof *r);
  r->self = o;
  *(jc_iser **)((char *)(intptr_t)o + 8) = r;
}

void jc_ser_read_init(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  jc_ser_read_init_null(o);
  jc_iser *r = *(jc_iser **)((char *)(intptr_t)o + 8);
  r->in = in;
  uint32_t magic = (uint32_t)r_i32(r);
  int32_t version = r_i32(r);
  if (magic != SER_MAGIC || version != SER_VERSION) {
    ser_throw("java/io/StreamCorruptedException", "invalid stream header");
  }
}

int64_t jc_ser_read_object(int64_t o) {
  jc_iser *r = iser_of(o);
  return read_object(r, 0);
}

int64_t jc_ser_read_unshared(int64_t o) {
  jc_iser *r = iser_of(o);
  return read_object(r, 1);
}

void jc_ser_read_default(int64_t o) {
  jc_iser *r = iser_of(o);
  if (r->ctx == NULL || r->ctx->cur_index < 0 || r->ctx->cur_index >= r->ctx->count) {
    ser_throw("java/io/NotActiveException", "not in call to readObject");
    return;
  }
  r_expect(r, TAG_DEFAULT_START);
  r_fields_from(r, r->ctx->obj, &r->ctx->descs[r->ctx->cur_index]);
}

/* Public primitive reads. */
int32_t jc_ser_read_boolean(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_BOOL);
  return r_u8(r) != 0;
}
int32_t jc_ser_read_byte(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_BYTE);
  return (int8_t)r_u8(r);
}
int32_t jc_ser_read_unsigned_byte(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_BYTE);
  return (int32_t)r_u8(r);
}
int32_t jc_ser_read_short(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_SHORT);
  return (int16_t)r_u16(r);
}
int32_t jc_ser_read_unsigned_short(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_SHORT);
  return (int32_t)r_u16(r);
}
int32_t jc_ser_read_char(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_CHAR);
  return (int32_t)r_u16(r);
}
int32_t jc_ser_read_int(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_INT);
  return r_i32(r);
}
int64_t jc_ser_read_long(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_LONG);
  return r_i64(r);
}
int64_t jc_ser_read_float(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_FLOAT);
  return (int64_t)(uint32_t)r_i32(r);
}
int64_t jc_ser_read_double(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_DOUBLE);
  return r_i64(r);
}

int64_t jc_ser_read_utf(int64_t o) {
  jc_iser *r = iser_of(o);
  r_expect(r, TAG_PUB_UTF);
  int32_t n = (int32_t)r_u16(r);
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)n + 1);
  r_bytes(r, buf, n);
  char *out = (char *)GC_MALLOC((size_t)n * 3 + 1);
  int32_t k = 0;
  for (int32_t i = 0; i < n;) {
    uint32_t c = buf[i++];
    if (c >= 0xE0) {
      c = ((c & 0x0F) << 12) | ((uint32_t)(buf[i] & 0x3F) << 6) |
          (uint32_t)(buf[i + 1] & 0x3F);
      i += 2;
    } else if (c >= 0xC0) {
      c = ((c & 0x1F) << 6) | (uint32_t)(buf[i] & 0x3F);
      i += 1;
    }
    if (c < 0x80) {
      out[k++] = (char)c;
    } else if (c < 0x800) {
      out[k++] = (char)(0xC0 | (c >> 6));
      out[k++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[k++] = (char)(0xE0 | (c >> 12));
      out[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[k++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[k] = '\0';
  return jc_string_from_utf8(out, k);
}

void jc_ser_read_fully_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_iser *r = iser_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  uint32_t tag = r_u8(r);
  if (tag == TAG_PUB_BYTES) {
    int32_t n = r_i32(r);
    if (n < 0) ser_throw("java/io/StreamCorruptedException", "bad byte count");
    int32_t copy = n < len ? n : len;
    if (copy > 0) r_bytes(r, (uint8_t *)a->data + off, copy);
    if (n > copy) {
      uint8_t *skip = (uint8_t *)GC_MALLOC((size_t)(n - copy));
      r_bytes(r, skip, n - copy);
    }
    return;
  }
  if (tag == TAG_PUB_CHARS) {
    int32_t n = r_i32(r);
    if (n < 0) ser_throw("java/io/StreamCorruptedException", "bad char count");
    for (int32_t i = 0; i < n; i++) {
      uint32_t c = r_u16(r);
      if (i < len) ((uint8_t *)a->data)[off + i] = (uint8_t)c;
    }
    return;
  }
  ser_throw("java/io/StreamCorruptedException", "expected block data");
}

void jc_ser_read_fully(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_ser_read_fully_range(o, arr, 0, a->length);
}

int32_t jc_ser_read_skip(int64_t o, int32_t n) {
  jc_iser *r = iser_of(o);
  if (n <= 0) return 0;
  uint32_t tag = r_u8(r);
  if (tag == TAG_PUB_BYTES) {
    int32_t len = r_i32(r);
    if (len < 0) ser_throw("java/io/StreamCorruptedException", "bad byte count");
    int32_t take = len < n ? len : n;
    uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)(take > 0 ? take : 1));
    if (take > 0) r_bytes(r, tmp, take);
    if (len > take) {
      uint8_t *rest = (uint8_t *)GC_MALLOC((size_t)(len - take));
      r_bytes(r, rest, len - take);
    }
    return take;
  }
  ser_throw("java/io/StreamCorruptedException", "expected block data");
  return 0;
}

int32_t jc_ser_read_available(int64_t o) {
  jc_iser *r = iser_of(o);
  int32_t n = r->len - r->pos;
  if (r->in != 0) n += jc_is_available(r->in);
  return n;
}

void jc_ser_read_close(int64_t o) {
  if (o == 0) return;
  jc_iser *r = *(jc_iser **)((char *)(intptr_t)o + 8);
  if (r == NULL || r->closed) return;
  if (r->in != 0) jc_is_close_virtual(r->in);
  r->closed = 1;
}

int32_t jc_ser_read_replace_enable(int64_t o, int32_t enable) {
  jc_iser *r = iser_of(o);
  int32_t old = r->replace_enabled;
  r->replace_enabled = enable != 0;
  return old;
}

/* ------------------------------------------------------ ObjectStreamClass */

typedef struct jc_osf {
  const char *name;
  const char *desc;
  int32_t offset;
  int32_t unshared;
} jc_osf;

typedef struct jc_osc {
  jc_class *cls;
  char *name;
  int64_t suid;
  int32_t fieldCount;
  jc_osf *fields;
  int32_t serializable;
} jc_osc;

static jc_osc *osc_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_osc *d = *(jc_osc **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static jc_osf *osf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_osf *f = *(jc_osf **)((char *)(intptr_t)o + 8);
  if (f == NULL) jc_throw_null();
  return f;
}

static int64_t new_osf_object(jc_osf *f) {
  jc_class *k = jc_class_for_name("java/io/ObjectStreamField");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_osf **)((char *)o + 8) = f;
  return (int64_t)(intptr_t)o;
}

static const char *desc_of_class(jc_class *k) {
  const char *n = k->name;
  if (strcmp(n, "int") == 0) return "I";
  if (strcmp(n, "long") == 0) return "J";
  if (strcmp(n, "short") == 0) return "S";
  if (strcmp(n, "byte") == 0) return "B";
  if (strcmp(n, "char") == 0) return "C";
  if (strcmp(n, "boolean") == 0) return "Z";
  if (strcmp(n, "float") == 0) return "F";
  if (strcmp(n, "double") == 0) return "D";
  if (n[0] == '[') return n;
  char *out = (char *)GC_MALLOC(strlen(n) + 3);
  out[0] = 'L';
  strcpy(out + 1, n);
  strcat(out, ";");
  return out;
}

static char *dotted_name(const char *name) {
  size_t n = strlen(name);
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) out[i] = name[i] == '/' ? '.' : name[i];
  out[n] = '\0';
  return out;
}

int64_t jc_ser_class_lookup(int64_t cls, int32_t all) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  int serializable = class_is_serializable(k);
  if (!all && !serializable) return 0;
  jc_osc *d = (jc_osc *)GC_MALLOC(sizeof(jc_osc));
  memset(d, 0, sizeof *d);
  d->cls = k;
  d->name = dotted_name(k->name);
  d->serializable = serializable;
  d->suid = serializable ? serial_uid_of(k) : 0;
  const jc_serial_class *si = ser_info(k);
  int32_t count = (serializable && si != NULL && !class_is_enum(k) && !class_is_externalizable(k))
                      ? si->fcount
                      : 0;
  d->fieldCount = count;
  if (count > 0) {
    d->fields = (jc_osf *)GC_MALLOC(sizeof(jc_osf) * (size_t)count);
    int32_t off = 0;
    for (int32_t i = 0; i < count; i++) {
      d->fields[i].name = si->fields[i].name;
      d->fields[i].desc = si->fields[i].desc;
      d->fields[i].offset = off;
      d->fields[i].unshared = 0;
      char t = si->fields[i].desc[0];
      if (t == 'Z' || t == 'B') off += 1;
      else if (t == 'C' || t == 'S') off += 2;
      else if (t == 'I' || t == 'F') off += 4;
      else if (t == 'J' || t == 'D') off += 8;
      else off += 4;
    }
  }
  jc_class *ok = jc_class_for_name("java/io/ObjectStreamClass");
  jc_object *o = (jc_object *)jc_alloc(ok);
  *(jc_osc **)((char *)o + 8) = d;
  return (int64_t)(intptr_t)o;
}

int64_t jc_ser_class_getName(int64_t o) { return str_from_cstr(osc_of(o)->name); }
int64_t jc_ser_class_getSerialVersionUID(int64_t o) { return osc_of(o)->suid; }
int64_t jc_ser_class_forClass(int64_t o) { return (int64_t)(intptr_t)osc_of(o)->cls; }

int64_t jc_ser_class_getFields(int64_t o) {
  jc_osc *d = osc_of(o);
  jc_class *arrk = jc_class_for_name("[Ljava/io/ObjectStreamField;");
  if (arrk == NULL) {
    ser_throw("java/io/ObjectStreamException", "ObjectStreamField array not available");
    return 0;
  }
  jc_array *a = (jc_array *)jc_newarray(arrk, d->fieldCount, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < d->fieldCount; i++) slots[i] = new_osf_object(&d->fields[i]);
  return (int64_t)(intptr_t)a;
}

int64_t jc_ser_class_getField(int64_t o, int64_t name) {
  jc_osc *d = osc_of(o);
  if (name == 0) jc_throw_null();
  const char *n = utf8_dup_cstr(name);
  for (int32_t i = 0; i < d->fieldCount; i++) {
    if (strcmp(d->fields[i].name, n) == 0) return new_osf_object(&d->fields[i]);
  }
  return 0;
}

int64_t jc_ser_class_toString(int64_t o) {
  jc_osc *d = osc_of(o);
  char buf[512];
  snprintf(buf, sizeof buf, "%s: static final long serialVersionUID = %lldL;",
           d->name, (long long)d->suid);
  return str_from_cstr(buf);
}

/* ObjectStreamField */
void jc_ser_field_init_unshared(int64_t o, int64_t name, int64_t type, int32_t unshared) {
  if (o == 0 || name == 0 || type == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)type;
  jc_osf *f = (jc_osf *)GC_MALLOC(sizeof(jc_osf));
  f->name = utf8_dup_cstr(name);
  f->desc = desc_of_class(k);
  f->offset = 0;
  f->unshared = unshared != 0;
  *(jc_osf **)((char *)(intptr_t)o + 8) = f;
}

void jc_ser_field_init(int64_t o, int64_t name, int64_t type) {
  jc_ser_field_init_unshared(o, name, type, 0);
}

int64_t jc_ser_field_getName(int64_t o) { return str_from_cstr(osf_of(o)->name); }
int32_t jc_ser_field_getTypeCode(int64_t o) {
  const char *d = osf_of(o)->desc;
  return d != NULL && d[0] ? (int32_t)(unsigned char)d[0] : 0;
}
int64_t jc_ser_field_getTypeString(int64_t o) {
  jc_osf *f = osf_of(o);
  if (f->desc == NULL) return 0;
  char t = f->desc[0];
  if (t != 'L' && t != '[') return 0;
  return str_from_cstr(f->desc);
}
int64_t jc_ser_field_getType(int64_t o) {
  jc_osf *f = osf_of(o);
  const char *d = f->desc ? f->desc : "Ljava/lang/Object;";
  const char *name = NULL;
  if (d[0] == 'L') {
    size_t n = strlen(d);
    char *tmp = (char *)GC_MALLOC(n + 1);
    memcpy(tmp, d + 1, n - 2);
    tmp[n - 2] = '\0';
    name = tmp;
  } else if (d[0] == '[') {
    name = d;
  } else {
    switch (d[0]) {
      case 'Z': name = "boolean"; break;
      case 'B': name = "byte"; break;
      case 'C': name = "char"; break;
      case 'S': name = "short"; break;
      case 'I': name = "int"; break;
      case 'J': name = "long"; break;
      case 'F': name = "float"; break;
      case 'D': name = "double"; break;
      default: name = "java/lang/Object"; break;
    }
  }
  jc_class *k = jc_class_for_name(name);
  return (int64_t)(intptr_t)k;
}
int32_t jc_ser_field_isPrimitive(int64_t o) {
  jc_osf *f = osf_of(o);
  char t = f->desc ? f->desc[0] : 'L';
  return t != 'L' && t != '[';
}
int32_t jc_ser_field_getOffset(int64_t o) { return osf_of(o)->offset; }
int32_t jc_ser_field_isUnshared(int64_t o) { return osf_of(o)->unshared; }
int64_t jc_ser_field_toString(int64_t o) {
  jc_osf *f = osf_of(o);
  size_t n = strlen(f->desc ? f->desc : "") + strlen(f->name ? f->name : "") + 2;
  char *buf = (char *)GC_MALLOC(n);
  snprintf(buf, n, "%s %s", f->desc ? f->desc : "", f->name ? f->name : "");
  return str_from_cstr(buf);
}
