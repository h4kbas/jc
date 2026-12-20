/* JNI bridge: System.loadLibrary, symbol resolution, JNIEnv table, upcalls,
 * local/global references and monitor operations.
 *
 * Native method entry points are invoked through the portable jc_abi_call
 * trampoline (the libffi role for this target matrix), and Java upcalls use
 * the same trampoline with the uniform i64 Java calling convention. */
#include "jc.h"
#include "jc_jni.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#ifndef JC_JNI_MAX_ARGS
#define JC_JNI_MAX_ARGS 64
#endif

/* ------------------------------------------------------------ metadata */

static const jc_jni_class *g_jni_classes;
static int32_t g_jni_count;

void jc_register_jni(const jc_jni_class *classes, int32_t count) {
  g_jni_classes = classes;
  g_jni_count = count;
}

static const jc_jni_class *jni_class_info(jc_class *k) {
  jc_class *canon = jc_class_canonical(k);
  for (int32_t i = 0; i < g_jni_count; i++) {
    if (g_jni_classes[i].cls == k || g_jni_classes[i].cls == canon)
      return &g_jni_classes[i];
  }
  return NULL;
}

const jc_jni_field *jc_jni_fields_for(jc_class *cls, int32_t *count) {
  if (count != NULL) *count = 0;
  const jc_jni_class *ic = jni_class_info(cls);
  if (ic == NULL || ic->fields == NULL) return NULL;
  if (count != NULL) *count = ic->fcount;
  return ic->fields;
}

static const jc_jni_method *jni_find_method(jc_class *cls, const char *name,
                                            const char *desc, int want_static) {
  static const jc_jni_method builtin_obj_toString = {
      NULL, "toString", "()Ljava/lang/String;", (void *)jc_obj_toString, 1, 0};
  static const jc_jni_method builtin_throwable_toString = {
      NULL, "toString", "()Ljava/lang/String;", (void *)jc_throwable_to_string, 1, 0};
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_jni_class *ic = jni_class_info(c);
    if (ic != NULL) {
      for (int32_t i = 0; i < ic->mcount; i++) {
        const jc_jni_method *m = &ic->methods[i];
        if (strcmp(m->name, name) != 0 || strcmp(m->desc, desc) != 0) continue;
        if (want_static >= 0 && ((m->flags & 1) != 0) != (want_static != 0)) continue;
        return m;
      }
    }
    if (strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0 &&
        want_static != 1) {
      if (strcmp(c->name, "java/lang/Throwable") == 0)
        return &builtin_throwable_toString;
      if (strcmp(c->name, "java/lang/Object") == 0) return &builtin_obj_toString;
    }
  }
  return NULL;
}

static const jc_jni_field *jni_find_field(jc_class *cls, const char *name,
                                          const char *desc, int want_static) {
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_jni_class *ic = jni_class_info(c);
    if (ic == NULL) continue;
    for (int32_t i = 0; i < ic->fcount; i++) {
      const jc_jni_field *f = &ic->fields[i];
      if (strcmp(f->name, name) != 0 || strcmp(f->desc, desc) != 0) continue;
      if (((f->flags & 1) != 0) != (want_static != 0)) continue;
      return f;
    }
  }
  return NULL;
}

/* ----------------------------------------------------- local/global refs */

#define JNI_REF_MAGIC 0x4a4e4952u
enum {
  JNI_REF_LOCAL = 1,
  JNI_REF_GLOBAL = 2,
  JNI_REF_WEAK = 3
};

typedef struct jni_ref {
  uint32_t magic;
  int32_t kind;
  void *obj;          /* referent for local/global refs */
  void **weak_cell;   /* GC-atomic cell for weak global refs */
  struct jni_ref *next;
} jni_ref;

typedef struct jni_local_frame {
  struct jni_local_frame *prev;
  jni_ref **refs;
  int32_t count;
  int32_t cap;
  int32_t depth;
} jni_local_frame;

typedef struct jni_state {
  jni_local_frame *frame;
  int64_t pending; /* pending Java exception (raw object) */
  void **critical_objs; /* GC roots pinned by Get*Critical */
  int32_t critical_count;
  int32_t critical_cap;
  struct jni_state *all_next;
} jni_state;

static JC_THREAD_LOCAL jni_state *tls_jni_state;
#ifndef JC_NO_GC
static JC_THREAD_LOCAL int32_t tls_jni_gc_registered;
#endif
static JC_THREAD_LOCAL int32_t tls_jni_attached;
static JC_THREAD_LOCAL int32_t tls_jni_sp_registered;
static JNIEnv g_jni_env_handle;
static JavaVM g_java_vm_handle;
static pthread_mutex_t g_jni_ref_lock = PTHREAD_MUTEX_INITIALIZER;
static jni_ref *g_jni_global_refs;
static jni_state *g_jni_states;

static jni_state *jni_state_get(void) {
  if (tls_jni_state != NULL) return tls_jni_state;
  jni_state *st = (jni_state *)GC_MALLOC(sizeof *st);
  if (st == NULL) return NULL;
  memset(st, 0, sizeof *st);
  pthread_mutex_lock(&g_jni_ref_lock);
  st->all_next = g_jni_states;
  g_jni_states = st;
  pthread_mutex_unlock(&g_jni_ref_lock);
  tls_jni_state = st;
  return st;
}

static void jni_critical_push(void *raw) {
  jni_state *st = jni_state_get();
  if (st == NULL) return;
  if (st->critical_count == st->critical_cap) {
    int32_t cap = st->critical_cap ? st->critical_cap * 2 : 8;
    void **grown = (void **)GC_MALLOC(sizeof(void *) * (size_t)cap);
    if (grown == NULL) return;
    if (st->critical_count > 0) {
      memcpy(grown, st->critical_objs, sizeof(void *) * (size_t)st->critical_count);
    }
    st->critical_objs = grown;
    st->critical_cap = cap;
  }
  st->critical_objs[st->critical_count++] = raw;
}

static void jni_critical_remove(void *raw) {
  jni_state *st = tls_jni_state;
  if (st == NULL || st->critical_count <= 0) return;
  for (int32_t i = st->critical_count - 1; i >= 0; i--) {
    if (st->critical_objs[i] == raw) {
      st->critical_objs[i] = st->critical_objs[--st->critical_count];
      return;
    }
  }
  st->critical_objs[--st->critical_count] = NULL;
}

static jni_local_frame *jni_frame_new(int32_t cap) {
  jni_local_frame *f = (jni_local_frame *)GC_MALLOC(sizeof *f);
  if (f == NULL) return NULL;
  memset(f, 0, sizeof *f);
  f->cap = cap > 0 ? cap : 16;
  f->refs = (jni_ref **)GC_MALLOC(sizeof(jni_ref *) * (size_t)f->cap);
  if (f->refs == NULL) {
    GC_FREE(f);
    return NULL;
  }
  return f;
}

static jobject jni_new_local_raw(void *raw) {
  if (raw == NULL) return NULL;
  jni_state *st = jni_state_get();
  if (st == NULL) return NULL;
  if (st->frame == NULL) {
    st->frame = jni_frame_new(16);
    if (st->frame == NULL) return NULL;
  }
  jni_local_frame *f = st->frame;
  if (f->count == f->cap) {
    int32_t cap = f->cap * 2;
    jni_ref **grown = (jni_ref **)GC_MALLOC(sizeof(jni_ref *) * (size_t)cap);
    if (grown == NULL) return NULL;
    memcpy(grown, f->refs, (size_t)f->count * sizeof(jni_ref *));
    GC_FREE(f->refs);
    f->refs = grown;
    f->cap = cap;
  }
  jni_ref *r = (jni_ref *)GC_MALLOC(sizeof *r);
  if (r == NULL) return NULL;
  memset(r, 0, sizeof *r);
  r->magic = JNI_REF_MAGIC;
  r->kind = JNI_REF_LOCAL;
  r->obj = raw;
  f->refs[f->count++] = r;
  return (jobject)r;
}

static void *jni_unwrap(jobject ref) {
  if (ref == NULL) return NULL;
  jni_ref *r = (jni_ref *)(void *)ref;
  if (r->magic != JNI_REF_MAGIC) return (void *)ref;
  if (r->kind == JNI_REF_LOCAL || r->kind == JNI_REF_GLOBAL) return r->obj;
  if (r->kind == JNI_REF_WEAK && r->weak_cell != NULL) {
    return *(void *volatile *)r->weak_cell;
  }
  return NULL;
}

static jobject jni_local_ref_raw(int64_t raw) {
  return jni_new_local_raw((void *)(intptr_t)raw);
}

static void jni_frame_free(jni_local_frame *f) {
  if (f == NULL) return;
  for (int32_t i = 0; i < f->count; i++) {
    if (f->refs[i] != NULL) {
      f->refs[i]->magic = 0;
      GC_FREE(f->refs[i]);
    }
  }
  GC_FREE(f->refs);
  GC_FREE(f);
}

static int jni_local_push(int32_t capacity) {
  jni_state *st = jni_state_get();
  if (st == NULL) return 0;
  jni_local_frame *f = jni_frame_new(capacity);
  if (f == NULL) return 0;
  f->prev = st->frame;
  f->depth = st->frame != NULL ? st->frame->depth + 1 : 1;
  st->frame = f;
  return 1;
}

static void jni_local_pop_to_depth(int32_t depth) {
  jni_state *st = tls_jni_state;
  if (st == NULL) return;
  while (st->frame != NULL && st->frame->depth > depth) {
    jni_local_frame *f = st->frame;
    st->frame = f->prev;
    jni_frame_free(f);
  }
}

static jobject jni_local_pop(jobject result) {
  jni_state *st = jni_state_get();
  if (st == NULL || st->frame == NULL) return result;
  void *raw = jni_unwrap(result);
  jni_local_frame *f = st->frame;
  st->frame = f->prev;
  jni_frame_free(f);
  if (raw != NULL) return jni_new_local_raw(raw);
  return NULL;
}

static void jni_local_delete(jobject obj) {
  if (obj == NULL) return;
  jni_ref *target = (jni_ref *)(void *)obj;
  jni_state *st = tls_jni_state;
  if (st == NULL) return;
  for (jni_local_frame *f = st->frame; f != NULL; f = f->prev) {
    for (int32_t i = f->count - 1; i >= 0; i--) {
      if (f->refs[i] == target) {
        f->refs[i] = f->refs[--f->count];
        target->magic = 0;
        GC_FREE(target);
        return;
      }
    }
  }
}

static jobject jni_global_ref_new(jobject ref, int32_t weak) {
  void *raw = jni_unwrap(ref);
  if (raw == NULL) return NULL;
  jni_ref *n = (jni_ref *)GC_MALLOC(sizeof *n);
  if (n == NULL) return NULL;
  memset(n, 0, sizeof *n);
  n->magic = JNI_REF_MAGIC;
  if (weak) {
    n->kind = JNI_REF_WEAK;
    n->weak_cell = (void **)GC_MALLOC_ATOMIC(sizeof(void *));
    if (n->weak_cell == NULL) {
      GC_FREE(n);
      return NULL;
    }
    *(void **)n->weak_cell = raw;
#ifndef JC_NO_GC
    GC_general_register_disappearing_link(n->weak_cell, raw);
#endif
  } else {
    n->kind = JNI_REF_GLOBAL;
    n->obj = raw;
  }
  pthread_mutex_lock(&g_jni_ref_lock);
  n->next = g_jni_global_refs;
  g_jni_global_refs = n;
  pthread_mutex_unlock(&g_jni_ref_lock);
  return (jobject)n;
}

static void jni_global_ref_delete(jobject ref) {
  if (ref == NULL) return;
  jni_ref *target = (jni_ref *)(void *)ref;
  pthread_mutex_lock(&g_jni_ref_lock);
  int found = 0;
  for (jni_ref **pp = &g_jni_global_refs; *pp != NULL; pp = &(*pp)->next) {
    if (*pp == target) {
      *pp = target->next;
      found = 1;
      break;
    }
  }
  pthread_mutex_unlock(&g_jni_ref_lock);
  if (!found) return;
  if (target->magic != JNI_REF_MAGIC ||
      (target->kind != JNI_REF_GLOBAL && target->kind != JNI_REF_WEAK)) {
    return;
  }
  if (target->weak_cell != NULL) {
#ifndef JC_NO_GC
    GC_unregister_disappearing_link(target->weak_cell);
#endif
    GC_FREE(target->weak_cell);
    target->weak_cell = NULL;
  }
  target->magic = 0;
  GC_FREE(target);
}

static jobjectRefType jni_object_ref_type(jobject obj) {
  if (obj == NULL) return JNIInvalidRefType;
  jni_ref *target = (jni_ref *)(void *)obj;
  jni_state *st = tls_jni_state;
  if (st != NULL) {
    for (jni_local_frame *f = st->frame; f != NULL; f = f->prev) {
      for (int32_t i = 0; i < f->count; i++) {
        if (f->refs[i] == target) return JNILocalRefType;
      }
    }
  }
  pthread_mutex_lock(&g_jni_ref_lock);
  for (jni_ref *n = g_jni_global_refs; n != NULL; n = n->next) {
    if (n == target) {
      jobjectRefType t = n->kind == JNI_REF_WEAK ? JNIWeakGlobalRefType : JNIGlobalRefType;
      pthread_mutex_unlock(&g_jni_ref_lock);
      return t;
    }
  }
  pthread_mutex_unlock(&g_jni_ref_lock);
  return JNIInvalidRefType;
}

/* ------------------------------------------------------------ exceptions */

static int64_t jni_make_exception(jc_class *k, const char *msg) {
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  if (k == NULL) return 0;
  jc_throwable *t = (jc_throwable *)jc_alloc(k);
  if (msg != NULL) {
    t->message = (jc_string *)(intptr_t)jc_string_from_utf8(msg, (int32_t)strlen(msg));
  }
  int64_t out = (int64_t)(intptr_t)t;
  jc_throwable_fillInStackTrace(out);
  return out;
}

static void jni_set_pending(int64_t exc) {
  jni_state *st = jni_state_get();
  if (st != NULL && st->pending == 0) st->pending = exc;
}

static void jni_raise(const char *cls, const char *msg) {
  jni_state *st = jni_state_get();
  if (st != NULL && st->pending != 0) return;
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jni_set_pending(jni_make_exception(k, msg));
}

static int64_t jni_take_pending(void) {
  jni_state *st = jni_state_get();
  if (st == NULL) return 0;
  int64_t v = st->pending;
  st->pending = 0;
  return v;
}

/* -------------------------------------------------------------- strings */

static uint16_t *jni_utf16_from_mutf8(const char *s, int32_t *out_len) {
  size_t n = 0;
  if (s != NULL) {
    size_t cap = strlen(s) + 1;
    uint16_t *tmp = (uint16_t *)malloc(cap * sizeof(uint16_t));
    if (tmp == NULL) return NULL;
    size_t i = 0;
    while (s[i] != '\0') {
      uint8_t c = (uint8_t)s[i++];
      uint32_t v;
      if (c < 0x80) {
        v = c;
      } else if ((c & 0xE0) == 0xC0 && s[i] != '\0') {
        v = ((uint32_t)(c & 0x1F) << 6) | ((uint8_t)s[i++] & 0x3F);
      } else if ((c & 0xF0) == 0xE0 && s[i] != '\0' && s[i + 1] != '\0') {
        v = ((uint32_t)(c & 0x0F) << 12) |
            (((uint8_t)s[i] & 0x3F) << 6) | ((uint8_t)s[i + 1] & 0x3F);
        i += 2;
      } else if ((c & 0xF8) == 0xF0 && s[i] != '\0' && s[i + 1] != '\0' && s[i + 2] != '\0') {
        v = ((uint32_t)(c & 0x07) << 18) |
            (((uint8_t)s[i] & 0x3F) << 12) |
            (((uint8_t)s[i + 1] & 0x3F) << 6) | ((uint8_t)s[i + 2] & 0x3F);
        i += 3;
        if (v >= 0x10000) {
          v -= 0x10000;
          tmp[n++] = (uint16_t)(0xD800 + (v >> 10));
          tmp[n++] = (uint16_t)(0xDC00 + (v & 0x3FF));
          continue;
        }
      } else {
        v = 0xFFFD;
      }
      tmp[n++] = (uint16_t)v;
    }
    tmp[n] = 0;
    *out_len = (int32_t)n;
    return tmp;
  }
  *out_len = 0;
  uint16_t *empty = (uint16_t *)malloc(sizeof(uint16_t));
  if (empty != NULL) empty[0] = 0;
  return empty;
}

static char *jni_mutf8_from_utf16(const uint16_t *chars, int32_t len, int32_t *out_len) {
  size_t cap = (size_t)len * 3 + 1;
  char *out = (char *)malloc(cap);
  if (out == NULL) return NULL;
  size_t n = 0;
  for (int32_t i = 0; i < len; i++) {
    uint16_t c = chars[i];
    if (c == 0) {
      out[n++] = (char)0xC0;
      out[n++] = (char)0x80;
    } else if (c < 0x80) {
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
  if (out_len != NULL) *out_len = (int32_t)n;
  return out;
}

static char *jni_utf8_from_jstring(jobject obj) {
  if (obj == NULL) return NULL;
  jc_string *s = (jc_string *)(intptr_t)obj;
  int32_t len = 0;
  return jni_mutf8_from_utf16(s->chars, s->length, &len);
}

static int32_t jni_mutf8_len(const uint16_t *chars, int32_t len) {
  int32_t n = 0;
  for (int32_t i = 0; i < len; i++) {
    uint16_t c = chars[i];
    if (c == 0) n += 2;
    else if (c < 0x80) n += 1;
    else if (c < 0x800) n += 2;
    else n += 3;
  }
  return n;
}

static jstring jni_new_string_utf16(const uint16_t *chars, int32_t len) {
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = jc_class_for_name("java/lang/String");
  s->length = len;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len > 0 && chars != NULL) memcpy(s->chars, chars, sizeof(uint16_t) * (size_t)len);
  s->chars[len] = 0;
  return (jstring)jni_new_local_raw(s);
}

static jstring jni_new_string_mutf8(const char *utf) {
  if (utf == NULL) return NULL;
  int32_t len = 0;
  uint16_t *chars = jni_utf16_from_mutf8(utf, &len);
  if (chars == NULL) return NULL;
  jstring s = jni_new_string_utf16(chars, len);
  free(chars);
  return s;
}

/* ----------------------------------------------------- method descriptors */

static void jni_skip_one_type(const char **pp, char *kind) {
  const char *p = *pp;
  char k = *p;
  if (k == '[') {
    while (*p == '[') p++;
    if (*p == 'L') {
      while (*p && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p) {
      p++;
    }
    *kind = 'L';
    *pp = p;
    return;
  }
  if (k == 'L') {
    while (*p && *p != ';') p++;
    if (*p == ';') p++;
    *kind = 'L';
    *pp = p;
    return;
  }
  *kind = k;
  *pp = p + 1;
}

static int32_t jni_descriptor_param_count(const char *desc) {
  if (desc == NULL) return 0;
  const char *p = strchr(desc, '(');
  if (p == NULL) return 0;
  p++;
  int32_t n = 0;
  while (*p != ')' && *p != '\0') {
    char k = 0;
    jni_skip_one_type(&p, &k);
    n++;
  }
  return n;
}

static int32_t jni_descriptor_has_ret(const char *desc) {
  const char *p = desc ? strchr(desc, ')') : NULL;
  return p != NULL && p[1] != 'V' && p[1] != '\0';
}

static void jni_read_va_args(const jc_jni_method *m, va_list ap, jvalue *out, int32_t max) {
  if (m == NULL) return;
  const char *p = strchr(m->desc, '(');
  if (p == NULL) return;
  p++;
  int32_t i = 0;
  while (*p != ')' && *p != '\0' && i < max) {
    char k = 0;
    jni_skip_one_type(&p, &k);
    switch (k) {
      case 'Z': out[i].z = (jboolean)va_arg(ap, int); break;
      case 'B': out[i].b = (jbyte)va_arg(ap, int); break;
      case 'C': out[i].c = (jchar)va_arg(ap, int); break;
      case 'S': out[i].s = (jshort)va_arg(ap, int); break;
      case 'I': out[i].i = (jint)va_arg(ap, int); break;
      case 'J': out[i].j = (jlong)va_arg(ap, jlong); break;
      case 'F': out[i].f = (jfloat)va_arg(ap, double); break;
      case 'D': out[i].d = (jdouble)va_arg(ap, double); break;
      case 'L': default: out[i].l = (jobject)va_arg(ap, jobject); break;
    }
    i++;
  }
}

static void jni_jvalue_to_i64(char kind, const jvalue *v, int64_t *out) {
  if (kind == 'L' || kind == '[') {
    *out = (int64_t)(intptr_t)jni_unwrap(v ? v->l : NULL);
    return;
  }
  if (v == NULL) {
    *out = 0;
    return;
  }
  switch (kind) {
    case 'Z': *out = v->z != 0; break;
    case 'B': *out = (int64_t)(int8_t)v->b; break;
    case 'C': *out = (int64_t)(uint16_t)v->c; break;
    case 'S': *out = (int64_t)(int16_t)v->s; break;
    case 'I': *out = (int64_t)(int32_t)v->i; break;
    case 'J': *out = (int64_t)v->j; break;
    case 'F': {
      uint32_t bits = 0;
      memcpy(&bits, &v->f, sizeof bits);
      *out = (int64_t)(uint64_t)bits;
      break;
    }
    case 'D': {
      int64_t bits = 0;
      memcpy(&bits, &v->d, sizeof bits);
      *out = bits;
      break;
    }
    default: *out = 0; break;
  }
}

static float jni_i64_to_float(int64_t raw) {
  uint32_t bits = (uint32_t)raw;
  float f = 0;
  memcpy(&f, &bits, sizeof f);
  return f;
}

static double jni_i64_to_double(int64_t raw) {
  double d = 0;
  memcpy(&d, &raw, sizeof d);
  return d;
}

/* ------------------------------------------------ Java upcalls from JNI */

/* mode: 0 virtual instance, 1 static, 2 nonvirtual instance, 3 constructor */
static int64_t jni_call_common(jobject obj_ref, jclass cls_ref, jmethodID mid,
                               const jvalue *args, int32_t mode) {
  jni_state *st = jni_state_get();
  if (st != NULL && st->pending != 0) return 0;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  if (m == NULL) {
    jni_raise("java/lang/NoSuchMethodError", "null jmethodID");
    return 0;
  }
  jobject obj = (jobject)jni_unwrap(obj_ref);
  jclass cls = (jclass)jni_unwrap(cls_ref);
  jc_class *target_cls = m->cls;
  if (mode == 0) {
    if (obj == NULL) {
      jni_raise("java/lang/NullPointerException", "null receiver");
      return 0;
    }
    target_cls = jc_class_of((int64_t)(intptr_t)obj);
  } else if (mode == 1) {
    if (cls != NULL) target_cls = (jc_class *)(intptr_t)cls;
  } else if (mode == 2) {
    if (cls != NULL) target_cls = (jc_class *)(intptr_t)cls;
  }
  const jc_jni_method *resolved = NULL;
  if (mode == 1) {
    resolved = jni_find_method(target_cls, m->name, m->desc, 1);
  } else {
    resolved = jni_find_method(target_cls, m->name, m->desc, 0);
  }
  const jc_jni_method *callm = resolved != NULL ? resolved : m;
  void *fn = callm->fn != NULL ? callm->fn : m->fn;
  if (fn == NULL) {
    jni_raise("java/lang/UnsatisfiedLinkError", "method has no compiled body");
    return 0;
  }
  if (mode == 1 || mode == 3) {
    int64_t init_exc = 0;
    if (jc_jni_ensure_class_caught(target_cls, &init_exc) != 0) {
      jni_set_pending(init_exc);
      return 0;
    }
  }
  int64_t jargs[JC_JNI_MAX_ARGS];
  int32_t ji = 0;
  if (mode != 1) {
    if (obj == NULL) {
      jni_raise("java/lang/NullPointerException", "null receiver");
      return 0;
    }
    jargs[ji++] = (int64_t)(intptr_t)obj;
  }
  const char *p = strchr(m->desc, '(');
  if (p == NULL) p = m->desc;
  else p++;
  int32_t ai = 0;
  while (*p != ')' && *p != '\0') {
    char k = 0;
    jni_skip_one_type(&p, &k);
    if (ji >= JC_JNI_MAX_ARGS) {
      jni_raise("java/lang/IllegalArgumentException", "too many JNI arguments");
      return 0;
    }
    const jvalue *v = args != NULL ? &args[ai] : NULL;
    if (k == '[') k = 'L';
    jni_jvalue_to_i64(k, v, &jargs[ji]);
    ji++;
    ai++;
  }
  int64_t raw = 0;
  int64_t exc = 0;
  int32_t has_ret = jni_descriptor_has_ret(m->desc);
  int32_t rc = jc_java_call_caught(fn, ji, jargs, has_ret, &raw, &exc);
  if (rc == 1) {
    jni_set_pending(exc);
    return 0;
  }
  if (rc != 0) {
    jni_raise("java/lang/RuntimeException", "JNI upcall failed");
    return 0;
  }
  return raw;
}

/* --------------------------------------------------------- field access */

static int64_t jni_field_slot(jobject obj_ref, jclass cls, jfieldID fid, int want_static) {
  (void)cls;
  const jc_jni_field *f = (const jc_jni_field *)(const void *)fid;
  if (f == NULL) return 0;
  int64_t *slot = NULL;
  if (want_static) {
    if (f->addr == 0) return 0;
    jc_class *fc = (jc_class *)jni_unwrap(cls);
    if (fc == NULL) fc = f->cls;
    if (f->desc != NULL && (f->desc[0] == 'L' || f->desc[0] == '[')) {
      if (f->access & 0x0040)
        return jc_static_get_in_ref_ordered(fc, (void *)(intptr_t)f->addr);
      return jc_static_get_in_ref(fc, (void *)(intptr_t)f->addr);
    }
    slot = jc_static_slot_ptr(fc, (void *)(intptr_t)f->addr);
    if (slot == NULL) return 0;
  } else {
    jobject obj = (jobject)jni_unwrap(obj_ref);
    if (obj == NULL) return 0;
    slot = (int64_t *)((char *)(intptr_t)obj + f->offset);
  }
  if (f->access & 0x0040) return __atomic_load_n(slot, __ATOMIC_SEQ_CST);
  if (f->access & 0x0010) return __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  return *slot;
}

static void jni_field_store(jobject obj_ref, jclass cls, jfieldID fid, int want_static, int64_t raw) {
  (void)cls;
  const jc_jni_field *f = (const jc_jni_field *)(const void *)(intptr_t)fid;
  if (f == NULL) return;
  int64_t *slot = NULL;
  if (want_static) {
    if (f->addr == 0) return;
    jc_class *fc = (jc_class *)jni_unwrap(cls);
    if (fc == NULL) fc = f->cls;
    if (f->desc != NULL && (f->desc[0] == 'L' || f->desc[0] == '[')) {
      if (f->access & 0x0050)
        jc_static_put_in_ref_ordered(fc, (void *)(intptr_t)f->addr, raw);
      else
        jc_static_put_in_ref(fc, (void *)(intptr_t)f->addr, raw);
      return;
    }
    slot = jc_static_slot_ptr(fc, (void *)(intptr_t)f->addr);
    if (slot == NULL) return;
  } else {
    jobject obj = (jobject)jni_unwrap(obj_ref);
    if (obj == NULL) return;
    slot = (int64_t *)((char *)(intptr_t)obj + f->offset);
  }
  if (f->access & 0x0040) __atomic_store_n(slot, raw, __ATOMIC_SEQ_CST);
  else if (f->access & 0x0010) __atomic_store_n(slot, raw, __ATOMIC_RELEASE);
  else *slot = raw;
}

/* ------------------------------------------------------- array helpers */

static int32_t jni_array_len(jarray arr_ref) {
  jarray arr = (jarray)jni_unwrap(arr_ref);
  if (arr == NULL) return 0;
  return ((jc_array *)(intptr_t)arr)->length;
}

static char *jni_array_data(jarray arr_ref) {
  jarray arr = (jarray)jni_unwrap(arr_ref);
  if (arr == NULL) return NULL;
  return ((jc_array *)(intptr_t)arr)->data;
}

static jobject jni_new_prim_array(const char *name, int32_t len) {
  if (len < 0) {
    jni_raise("java/lang/NegativeArraySizeException", "negative array size");
    return NULL;
  }
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    jni_raise("java/lang/NoClassDefFoundError", name);
    return NULL;
  }
  int32_t esize = 8;
  switch (name[1]) {
    case 'Z': case 'B': esize = 1; break;
    case 'C': case 'S': esize = 2; break;
    case 'I': case 'F': esize = 4; break;
    default: esize = 8; break;
  }
  jc_array *a = (jc_array *)jc_newarray(k, len, esize);
  return jni_new_local_raw(a);
}

static int jni_array_region_check(jarray arr, int32_t start, int32_t len) {
  int32_t alen = jni_array_len(arr);
  if (jni_unwrap(arr) == NULL || start < 0 || len < 0 || start + len > alen) {
    jni_raise("java/lang/ArrayIndexOutOfBoundsException", "array region out of bounds");
    return 0;
  }
  return 1;
}

static void *jni_array_copy_out(jarray arr, int32_t esize, jboolean *isCopy) {
  if (arr == NULL) return NULL;
  int32_t len = jni_array_len(arr);
  size_t bytes = (size_t)len * (size_t)esize;
  void *p = malloc(bytes > 0 ? bytes : 1);
  if (p == NULL) return NULL;
  if (bytes > 0) memcpy(p, jni_array_data(arr), bytes);
  if (isCopy != NULL) *isCopy = JNI_TRUE;
  return p;
}

static void jni_array_release(jarray arr, void *elems, int32_t esize, jint mode) {
  if (elems == NULL) return;
  if (mode != JNI_ABORT && arr != NULL) {
    int32_t len = jni_array_len(arr);
    size_t bytes = (size_t)len * (size_t)esize;
    if (bytes > 0) memcpy(jni_array_data(arr), elems, bytes);
  }
  if (mode != JNI_COMMIT) free(elems);
}

/* -------------------------------------------- native library loading */

typedef struct jni_library {
  void *handle;
  char *path;
  struct jni_library *next;
} jni_library;

typedef struct jni_registered_native {
  jc_class *cls;
  char *name;
  char *desc;
  void *fn;
  struct jni_registered_native *next;
} jni_registered_native;

static pthread_mutex_t g_jni_lib_lock = PTHREAD_MUTEX_INITIALIZER;
static jni_library *g_jni_libs;
static jni_library *g_jni_libs_tail;
static jni_registered_native *g_jni_registered;

typedef struct jni_temp_lib {
  char *key;
  char *path;
  struct jni_temp_lib *next;
} jni_temp_lib;

static pthread_mutex_t g_jni_temp_lock = PTHREAD_MUTEX_INITIALIZER;
static jni_temp_lib *g_jni_temps;

static char *jni_temp_cached(const char *key) {
  char *out = NULL;
  pthread_mutex_lock(&g_jni_temp_lock);
  for (jni_temp_lib *t = g_jni_temps; t != NULL; t = t->next) {
    if (strcmp(t->key, key) == 0) {
      out = (char *)malloc(strlen(t->path) + 1);
      if (out != NULL) strcpy(out, t->path);
      break;
    }
  }
  pthread_mutex_unlock(&g_jni_temp_lock);
  return out;
}

static char *jni_copy_str(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)malloc(n + 1);
  if (out != NULL) memcpy(out, s, n + 1);
  return out;
}

static void jni_temp_remember(const char *key, const char *path) {
  jni_temp_lib *t = (jni_temp_lib *)calloc(1, sizeof *t);
  if (t == NULL) return;
  t->key = jni_copy_str(key);
  t->path = jni_copy_str(path);
  pthread_mutex_lock(&g_jni_temp_lock);
  t->next = g_jni_temps;
  g_jni_temps = t;
  pthread_mutex_unlock(&g_jni_temp_lock);
}

void jc_jni_cleanup_temps(void) {
  pthread_mutex_lock(&g_jni_temp_lock);
  jni_temp_lib *list = g_jni_temps;
  g_jni_temps = NULL;
  pthread_mutex_unlock(&g_jni_temp_lock);
  while (list != NULL) {
    jni_temp_lib *next = list->next;
    if (list->path != NULL) {
      remove(list->path);
      free(list->path);
    }
    free(list->key);
    free(list);
    list = next;
  }
}

/* Shared with java.lang.foreign default/loader lookup so libraries loaded via
 * System.load/loadLibrary are visible to FFM symbol resolution. */
void *jc_jni_lookup_symbol(const char *name) {
  if (name == NULL) return NULL;
  void *fn = jc_dl_default_symbol(name);
  if (fn != NULL) return fn;
  pthread_mutex_lock(&g_jni_lib_lock);
  for (jni_library *l = g_jni_libs; l != NULL; l = l->next) {
    fn = jc_dl_symbol(l->handle, name);
    if (fn != NULL) break;
  }
  pthread_mutex_unlock(&g_jni_lib_lock);
  return fn;
}

static char *jni_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)malloc(n + 1);
  if (out != NULL) memcpy(out, s, n + 1);
  return out;
}

static void *jni_dlopen(const char *path) { return jc_dl_open(path); }

static void *jni_dlsym(void *handle, const char *name) {
  return jc_dl_symbol(handle, name);
}

static void *jni_dlsym_default(const char *name) {
  return jc_dl_default_symbol(name);
}

static void jni_dlclose(void *handle) {
  if (handle != NULL) jc_dl_close(handle);
}

static const char *jni_platform_libname(const char *name, char *buf, size_t cap) {
  jc_dl_library_name(name, buf, cap);
  return buf;
}

static int jni_library_loaded(const char *path) {
  for (jni_library *l = g_jni_libs; l != NULL; l = l->next) {
    if (l->path != NULL && strcmp(l->path, path) == 0) return 1;
  }
  return 0;
}

static int jni_open_library(const char *path, char **err) {
  void *handle = NULL;
  char resolved[4096];
  if (path == NULL || path[0] == '\0') {
    if (err) *err = jni_strdup("empty library path");
    return -1;
  }
  if (strchr(path, '/') != NULL || strchr(path, '\\') != NULL) {
    handle = jni_dlopen(path);
    if (handle == NULL) {
      if (path[0] != '/' && path[0] != '\\') {
        snprintf(resolved, sizeof resolved, "./%s", path);
        handle = jni_dlopen(resolved);
      }
    }
  } else {
    handle = jni_dlopen(path);
  }
  if (handle == NULL) {
    if (err) *err = jni_strdup("could not load library");
    return -1;
  }
  pthread_mutex_lock(&g_jni_lib_lock);
  int already = jni_library_loaded(path);
  pthread_mutex_unlock(&g_jni_lib_lock);
  if (already) {
    jni_dlclose(handle);
    return 0;
  }
  typedef jint(JNICALL *onload_fn)(JavaVM *, void *);
  void *onload_sym = jni_dlsym(handle, "JNI_OnLoad");
#if defined(_WIN32) && (defined(_M_IX86) || defined(__i386__))
  if (onload_sym == NULL) onload_sym = jni_dlsym(handle, "_JNI_OnLoad@8");
  if (onload_sym == NULL) onload_sym = jni_dlsym(handle, "_JNI_OnLoad");
#endif
  onload_fn onload = (onload_fn)onload_sym;
  if (onload != NULL) {
    jni_state *st = jni_state_get();
    int64_t saved_pending = st != NULL ? st->pending : 0;
    int32_t base_depth = st != NULL && st->frame != NULL ? st->frame->depth : 0;
    if (st != NULL) st->pending = 0;
    jni_local_push(32);
    jint ver = onload(&g_java_vm_handle, NULL);
    int64_t pending = st != NULL ? st->pending : 0;
    if (st != NULL) st->pending = saved_pending;
    jni_local_pop_to_depth(base_depth);
    if (pending != 0) {
      if (st != NULL) st->pending = pending;
      if (err) *err = jni_strdup("JNI_OnLoad threw an exception");
      jni_dlclose(handle);
      return -1;
    }
    if (ver < 0) {
      if (err) *err = jni_strdup("JNI_OnLoad failed");
      jni_dlclose(handle);
      return -1;
    }
  }
  pthread_mutex_lock(&g_jni_lib_lock);
  jni_library *lib = (jni_library *)calloc(1, sizeof *lib);
  if (lib != NULL) {
    lib->handle = handle;
    lib->path = jni_strdup(path);
    if (g_jni_libs_tail != NULL) g_jni_libs_tail->next = lib;
    else g_jni_libs = lib;
    g_jni_libs_tail = lib;
  }
  pthread_mutex_unlock(&g_jni_lib_lock);
  return 0;
}

static int jni_extract_resource_file(const char *key, const char *resbase,
                                     const char *altbase, char **out_path) {
  if (key == NULL || resbase == NULL) return -1;
  char *cached = jni_temp_cached(key);
  if (cached != NULL) {
#ifdef _WIN32
    if (_access(cached, 0) == 0) {
#else
    if (access(cached, F_OK) == 0) {
#endif
      if (out_path != NULL) *out_path = cached;
      else free(cached);
      return 0;
    }
    free(cached);
  }
  int32_t len = 0;
  const char *rname = NULL;
  const char *data = jc_find_resource_by_basename(resbase, &len, &rname);
  if (data == NULL && altbase != NULL && altbase[0] != '\0') {
    data = jc_find_resource_by_basename(altbase, &len, &rname);
  }
  if (data == NULL) return -1;
  (void)rname;
  const char *dot = strrchr(resbase, '.');
  const char *suffix = dot != NULL ? dot : "";
#ifdef _WIN32
  const char *tmpdir = getenv("TEMP");
  if (tmpdir == NULL || tmpdir[0] == '\0') tmpdir = getenv("TMP");
  if (tmpdir == NULL || tmpdir[0] == '\0') tmpdir = ".";
#else
  const char *tmpdir = getenv("TMPDIR");
  if (tmpdir == NULL || tmpdir[0] == '\0') tmpdir = "/tmp";
#endif
  char *path = jc_temp_create_file(tmpdir, "jc-nativelib-", suffix);
  if (path == NULL) return -1;
  FILE *f = fopen(path, "wb");
  if (f == NULL) {
    free(path);
    return -1;
  }
  if (len > 0 && fwrite(data, 1, (size_t)len, f) != (size_t)len) {
    fclose(f);
    remove(path);
    free(path);
    return -1;
  }
  fclose(f);
  jni_temp_remember(key, path);
  if (out_path != NULL) *out_path = path;
  else free(path);
  return 0;
}

static int jni_extract_and_open(const char *key, const char *resbase,
                                const char *altbase, char **err) {
  char *path = NULL;
  if (jni_extract_resource_file(key, resbase, altbase, &path) != 0) return -1;
  int rc = jni_open_library(path, err);
  free(path);
  return rc;
}

/* Search java.library.path/system properties and environment directories. */
static int jni_load_library_named(const char *name, char **err) {
  char mapped[1024];
  const char *libname = name;
  if (strchr(name, '/') != NULL || strchr(name, '\\') != NULL) {
    return jni_open_library(name, err);
  }
#ifdef _WIN32
  if (!(strlen(name) > 4 && (strcmp(name + strlen(name) - 4, ".dll") == 0))) {
    jni_platform_libname(name, mapped, sizeof mapped);
    libname = mapped;
  }
#elif defined(__APPLE__)
  if (!(strlen(name) > 6 && strcmp(name + strlen(name) - 6, ".dylib") == 0)) {
    jni_platform_libname(name, mapped, sizeof mapped);
    libname = mapped;
  }
#else
  if (!(strlen(name) > 3 && strcmp(name + strlen(name) - 3, ".so") == 0)) {
    jni_platform_libname(name, mapped, sizeof mapped);
    libname = mapped;
  }
#endif
  char *dirs_buf = NULL;
  const char *env_paths[4] = {NULL, NULL, NULL, NULL};
  int nenv = 0;
  const char *jp = getenv("JC_LIBRARY_PATH");
  if (jp != NULL) env_paths[nenv++] = jp;
#ifdef _WIN32
  const char *ld = getenv("PATH");
#elif defined(__APPLE__)
  const char *ld = getenv("DYLD_LIBRARY_PATH");
  const char *ld2 = getenv("LD_LIBRARY_PATH");
  if (ld == NULL) ld = ld2;
#else
  const char *ld = getenv("LD_LIBRARY_PATH");
#endif
  if (ld != NULL) env_paths[nenv++] = ld;
  int64_t key = jc_string_from_utf8("java.library.path", 17);
  int64_t prop = jc_system_getProperty(key);
  if (prop != 0) {
    dirs_buf = jni_utf8_from_jstring((jobject)(intptr_t)prop);
    if (dirs_buf != NULL) env_paths[nenv++] = dirs_buf;
  }
#ifdef _WIN32
  const char *sep = ";";
#else
  const char *sep = ":";
#endif
  for (int e = 0; e < nenv; e++) {
    const char *p = env_paths[e];
    while (p != NULL) {
      const char *end = strchr(p, sep[0]);
      size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
      if (len > 0 && len < 4000) {
        char dir[4096];
        memcpy(dir, p, len);
        dir[len] = '\0';
        jc_dl_add_search_dir(dir);
      }
      if (end == NULL) break;
      p = end + 1;
    }
  }
  char candidate[4096];
  if (jni_open_library(libname, NULL) == 0) {
    free(dirs_buf);
    return 0;
  }
  for (int e = 0; e < nenv; e++) {
    const char *p = env_paths[e];
    while (p != NULL) {
      const char *end = strchr(p, sep[0]);
      size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
      if (len > 0 && len < sizeof candidate - strlen(libname) - 2) {
        memcpy(candidate, p, len);
        candidate[len] = '\0';
        if (candidate[len - 1] != '/' && candidate[len - 1] != '\\') {
          candidate[len++] = '/';
          candidate[len] = '\0';
        }
        strncat(candidate, libname, sizeof candidate - strlen(candidate) - 1);
        if (jni_open_library(candidate, NULL) == 0) {
          free(dirs_buf);
          return 0;
        }
      }
      if (end == NULL) break;
      p = end + 1;
    }
  }
  /* Current directory fallback. */
  snprintf(candidate, sizeof candidate, "./%s", libname);
  if (jni_open_library(candidate, NULL) == 0) {
    free(dirs_buf);
    return 0;
  }
  free(dirs_buf);
  {
    char alt[1024];
    alt[0] = '\0';
    if (strncmp(libname, "lib", 3) == 0 && libname[3] != '\0') {
      snprintf(alt, sizeof alt, "%s", libname + 3);
    }
    if (jni_extract_and_open(libname, libname, alt[0] ? alt : NULL, NULL) == 0) {
      return 0;
    }
  }
  if (err) *err = jni_strdup("no such library");
  return -1;
}

/* JNI symbol mangling (Java_<class>_<method>[__<sig>]). */
static void jni_mangle_append(const char *s, char *out, size_t cap, size_t *pos) {
  static const char hex[] = "0123456789abcdef";
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    unsigned char c = *p;
    if (c == '/') {
      if (*pos + 1 < cap) out[(*pos)++] = '_';
    } else if (c == '_') {
      if (*pos + 2 < cap) { out[(*pos)++] = '_'; out[(*pos)++] = '1'; }
    } else if (c == ';') {
      if (*pos + 2 < cap) { out[(*pos)++] = '_'; out[(*pos)++] = '2'; }
    } else if (c == '[') {
      if (*pos + 2 < cap) { out[(*pos)++] = '_'; out[(*pos)++] = '3'; }
    } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9')) {
      if (*pos + 1 < cap) out[(*pos)++] = (char)c;
    } else {
      char buf[8];
      snprintf(buf, sizeof buf, "_0%04x", c);
      size_t n = strlen(buf);
      for (size_t i = 0; i < n && *pos + 1 < cap; i++) out[(*pos)++] = buf[i];
    }
  }
  if (*pos < cap) out[*pos] = '\0';
}

static void jni_mangle_descriptor_params(const char *desc, char *out, size_t cap, size_t *pos) {
  const char *p = strchr(desc, '(');
  if (p == NULL) return;
  p++;
  while (*p != ')' && *p != '\0') {
    char kind = 0;
    const char *start = p;
    jni_skip_one_type(&p, &kind);
    char one[512];
    size_t n = (size_t)(p - start);
    if (n >= sizeof one) n = sizeof one - 1;
    memcpy(one, start, n);
    one[n] = '\0';
    jni_mangle_append(one, out, cap, pos);
  }
}

static int jni_same_class(jc_class *a, jc_class *b) {
  if (a == b) return 1;
  return a != NULL && b != NULL && jc_class_canonical(a) == jc_class_canonical(b);
}

static void *jni_registered_lookup(jc_class *cls, const char *name, const char *desc) {
  pthread_mutex_lock(&g_jni_lib_lock);
  void *fn = NULL;
  for (jni_registered_native *r = g_jni_registered; r != NULL; r = r->next) {
    if (jni_same_class(r->cls, cls) && strcmp(r->name, name) == 0 && strcmp(r->desc, desc) == 0) {
      fn = r->fn;
      break;
    }
  }
  pthread_mutex_unlock(&g_jni_lib_lock);
  return fn;
}

static void *jni_resolve_symbol(jc_class *cls, const char *name, const char *desc) {
  void *fn = jni_registered_lookup(cls, name, desc);
  if (fn != NULL) return fn;
  char long1[2048], long2[2048], shortname[512];
  size_t pos = 0;
  snprintf(long1, sizeof long1, "Java_");
  pos = strlen(long1);
  jni_mangle_append(cls->name, long1, sizeof long1, &pos);
  if (pos + 1 < sizeof long1) long1[pos++] = '_';
  jni_mangle_append(name, long1, sizeof long1, &pos);
  long1[pos] = '\0';
  strncpy(long2, long1, sizeof long2 - 1);
  long2[sizeof long2 - 1] = '\0';
  pos = strlen(long2);
  if (pos + 2 < sizeof long2) { long2[pos++] = '_'; long2[pos++] = '_'; }
  jni_mangle_descriptor_params(desc, long2, sizeof long2, &pos);
  long2[pos] = '\0';
  pos = 0;
  jni_mangle_append(name, shortname, sizeof shortname, &pos);
  shortname[pos] = '\0';
  const char *cands[9];
  int ncand = 0;
  cands[ncand++] = long2;
  cands[ncand++] = long1;
  cands[ncand++] = shortname;
#if defined(_WIN32) && (defined(_M_IX86) || defined(__i386__))
  /* MSVC __stdcall exports are decorated _Name@N where N is the stack
     argument byte count (env + receiver + widened jvalue arguments). */
  int stack_bytes = 8;
  const char *d = strchr(desc, '(');
  if (d != NULL) {
    d++;
    while (*d != ')' && *d != '\0') {
      char k = 0;
      jni_skip_one_type(&d, &k);
      if (k == 'J' || k == 'D') stack_bytes += 8;
      else stack_bytes += 4;
    }
  }
  char dec1[2200], dec2[2200], dec3[2200], dec4[2200], dec5[2200], dec6[2200];
  char suffix[32];
  snprintf(suffix, sizeof suffix, "@%d", stack_bytes);
  snprintf(dec1, sizeof dec1, "_%s%s", long2, suffix);
  snprintf(dec2, sizeof dec2, "_%s%s", long1, suffix);
  snprintf(dec3, sizeof dec3, "_%s%s", shortname, suffix);
  snprintf(dec4, sizeof dec4, "_%s", long2);
  snprintf(dec5, sizeof dec5, "_%s", long1);
  snprintf(dec6, sizeof dec6, "_%s", shortname);
  cands[ncand++] = dec1;
  cands[ncand++] = dec2;
  cands[ncand++] = dec3;
  cands[ncand++] = dec4;
  cands[ncand++] = dec5;
  cands[ncand++] = dec6;
#endif
  for (int i = 0; i < ncand; i++) {
    for (jni_library *l = g_jni_libs; l != NULL; l = l->next) {
      fn = jni_dlsym(l->handle, cands[i]);
      if (fn != NULL) return fn;
    }
    fn = jni_dlsym_default(cands[i]);
    if (fn != NULL) return fn;
  }
  return NULL;
}

/* --------------------------------------------------- native invocation */

static jc_abi_kind jni_abi_kind(char k, int32_t *size) {
  switch (k) {
    case 'Z': *size = 1; return JC_ABI_U8;
    case 'B': *size = 1; return JC_ABI_I8;
    case 'C': *size = 2; return JC_ABI_U16;
    case 'S': *size = 2; return JC_ABI_I16;
    case 'I': *size = 4; return JC_ABI_I32;
    case 'J': *size = 8; return JC_ABI_I64;
    case 'F': *size = 4; return JC_ABI_F32;
    case 'D': *size = 8; return JC_ABI_F64;
    case 'L': default: *size = 8; return JC_ABI_PTR;
  }
}

int64_t jc_jni_invoke_native(jc_class *cls, const char *name, const char *desc,
                             int32_t is_static, int32_t sync, int64_t receiver,
                             const int64_t *args, int32_t nargs) {
  if (cls == NULL || name == NULL || desc == NULL) return 0;
  tls_jni_attached = 1;
  void *fn = jni_resolve_symbol(cls, name, desc);
  if (fn == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s.%s%s", cls->name, name, desc);
    jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, msg);
    return 0;
  }
  jni_state *st = jni_state_get();
  int64_t saved_pending = st != NULL ? st->pending : 0;
  int32_t base_depth = st != NULL && st->frame != NULL ? st->frame->depth : 0;
  if (st != NULL) st->pending = 0;
  if (st != NULL) jni_local_push(24);
  jobject cls_ref = is_static && cls != NULL ? jni_new_local_raw(cls) : NULL;
  jobject receiver_ref = !is_static && receiver != 0
                             ? jni_new_local_raw((void *)(intptr_t)receiver) : NULL;
  int64_t monitor = 0;
  if (sync) {
    monitor = is_static ? (int64_t)(intptr_t)cls : receiver;
    if (monitor != 0) jc_monitor_enter(monitor);
  }

  jc_abi_type types[JC_JNI_MAX_ARGS + 2];
  jc_abi_value vals[JC_JNI_MAX_ARGS + 2];
  unsigned char storage[(JC_JNI_MAX_ARGS + 2) * 8];
  memset(storage, 0, sizeof storage);
  int32_t nabi = 0;
  int32_t esize = 8;
  types[nabi] = jc_abi_scalar(JC_ABI_PTR);
  vals[nabi].data = &storage[nabi * 8];
  vals[nabi].size = 8;
  *(void **)&storage[nabi * 8] = (void *)&g_jni_env_handle;
  nabi++;
  types[nabi] = jc_abi_scalar(JC_ABI_PTR);
  vals[nabi].data = &storage[nabi * 8];
  vals[nabi].size = 8;
  if (is_static) *(void **)&storage[nabi * 8] = (void *)cls_ref;
  else *(void **)&storage[nabi * 8] = (void *)receiver_ref;
  nabi++;
  const char *p = strchr(desc, '(');
  if (p != NULL) p++;
  int32_t ai = 0;
  while (p != NULL && *p != ')' && *p != '\0' && nabi < JC_JNI_MAX_ARGS + 2) {
    char k = 0;
    jni_skip_one_type(&p, &k);
    int32_t sz = 8;
    jc_abi_kind ak = jni_abi_kind(k, &sz);
    types[nabi] = jc_abi_scalar(ak);
    vals[nabi].data = &storage[nabi * 8];
    vals[nabi].size = 8;
    int64_t raw = (args != NULL && ai < nargs) ? args[ai] : 0;
    switch (k) {
      case 'Z': *(uint8_t *)&storage[nabi * 8] = raw != 0; break;
      case 'B': *(int8_t *)&storage[nabi * 8] = (int8_t)raw; break;
      case 'C': *(uint16_t *)&storage[nabi * 8] = (uint16_t)raw; break;
      case 'S': *(int16_t *)&storage[nabi * 8] = (int16_t)raw; break;
      case 'I': *(int32_t *)&storage[nabi * 8] = (int32_t)raw; break;
      case 'J': *(int64_t *)&storage[nabi * 8] = raw; break;
      case 'F': *(float *)&storage[nabi * 8] = jni_i64_to_float(raw); break;
      case 'D': *(double *)&storage[nabi * 8] = jni_i64_to_double(raw); break;
      case 'L': default:
        *(void **)&storage[nabi * 8] =
            raw != 0 ? (void *)jni_new_local_raw((void *)(intptr_t)raw) : NULL;
        break;
    }
    (void)esize;
    nabi++;
    ai++;
  }
  const char *rp = strchr(desc, ')');
  char rk = 'V';
  if (rp != NULL && rp[1] != '\0') rk = rp[1];
  if (rk == '[') rk = 'L';
  int32_t rsize = 8;
  jc_abi_kind rak = rk == 'V' ? JC_ABI_VOID : jni_abi_kind(rk, &rsize);
  jc_abi_type rettype = jc_abi_scalar(rak);
  unsigned char retstore[16];
  memset(retstore, 0, sizeof retstore);
  int rc = jc_abi_call(fn, &rettype, types, nabi, -1, vals, &retstore);

  int64_t result = 0;
  if (rc == 0) {
    switch (rk) {
      case 'V': result = 0; break;
      case 'Z': result = *(uint8_t *)retstore != 0; break;
      case 'B': result = (int64_t)(int8_t)retstore[0]; break;
      case 'C': { uint16_t v = 0; memcpy(&v, retstore, 2); result = v; break; }
      case 'S': { int16_t v = 0; memcpy(&v, retstore, 2); result = (int64_t)v; break; }
      case 'I': { int32_t v = 0; memcpy(&v, retstore, 4); result = (int64_t)v; break; }
      case 'J': { int64_t v = 0; memcpy(&v, retstore, 8); result = v; break; }
      case 'F': { float f = 0; memcpy(&f, retstore, 4); uint32_t bits = 0; memcpy(&bits, &f, 4); result = (int64_t)(uint64_t)bits; break; }
      case 'D': { int64_t bits = 0; memcpy(&bits, retstore, 8); result = bits; break; }
      case 'L': default: {
        jobject h = NULL;
        memcpy(&h, retstore, sizeof h);
        result = (int64_t)(intptr_t)jni_unwrap(h);
        break;
      }
    }
  }
  jni_local_pop_to_depth(base_depth);
  if (sync && monitor != 0) {
    if (jc_monitor_owned_by_current(monitor)) jc_monitor_exit(monitor);
  }
  int64_t pending = st != NULL ? st->pending : 0;
  if (st != NULL) st->pending = saved_pending;
  if (rc != 0) {
    jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "native call ABI is not supported on this target");
    return 0;
  }
  if (pending != 0) {
    jc_throw(pending);
    return 0;
  }
  return result;
}

/* ---------------------------------------------------- System/Runtime.load */

void jc_system_loadLibrary(int64_t name) {
  if (name == 0) jc_throw_null();
  char *s = jni_utf8_from_jstring((jobject)(intptr_t)name);
  jc_security_check_link(s);
  tls_jni_attached = 1;
  char *err = NULL;
  int rc = s != NULL ? jni_load_library_named(s, &err) : -1;
  if (rc != 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "no %s in java.library.path", s != NULL ? s : "(null)");
    free(s);
    free(err);
    int64_t pending = jni_take_pending();
    if (pending != 0) {
      jc_throw(pending);
      return;
    }
    jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, msg);
  }
  free(s);
}

void jc_system_load(int64_t path) {
  if (path == 0) jc_throw_null();
  char *s = jni_utf8_from_jstring((jobject)(intptr_t)path);
  jc_security_check_link(s);
  tls_jni_attached = 1;
  char *err = NULL;
  int rc = s != NULL ? jni_open_library(s, &err) : -1;
  if (rc != 0 && s != NULL) {
    free(err);
    err = NULL;
    const char *base = strrchr(s, '/');
    base = base != NULL ? base + 1 : s;
    if (jc_find_resource_by_basename(base, NULL, NULL) != NULL) {
      rc = jni_extract_and_open(s, base, NULL, &err);
    }
  }
  if (rc != 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s", s ? s : "(null)");
    free(s);
    free(err);
    int64_t pending = jni_take_pending();
    if (pending != 0) {
      jc_throw(pending);
      return;
    }
    jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, msg);
  }
  free(err);
  free(s);
}

int64_t jc_system_mapLibraryName(int64_t name) {
  if (name == 0) jc_throw_null();
  char *s = jni_utf8_from_jstring((jobject)(intptr_t)name);
  if (s == NULL) return 0;
  char mapped[2048];
  jni_platform_libname(s, mapped, sizeof mapped);
  free(s);
  return jc_string_from_utf8(mapped, (int32_t)strlen(mapped));
}

void jc_runtime_loadLibrary(int64_t runtime, int64_t name) {
  (void)runtime;
  jc_system_loadLibrary(name);
}

void jc_runtime_load(int64_t runtime, int64_t path) {
  (void)runtime;
  jc_system_load(path);
}


static jobject jni_local_ref_obj(int64_t raw) {
  return jni_local_ref_raw(raw);
}

static int64_t jni_float_to_i64(jfloat v) {
  uint32_t bits = 0;
  memcpy(&bits, &v, sizeof bits);
  return (int64_t)(uint64_t)bits;
}

static int64_t jni_double_to_i64(jdouble v) {
  int64_t bits = 0;
  memcpy(&bits, &v, sizeof bits);
  return bits;
}

/* ------------------------------------------------ generated call methods */

static jobject JNICALL jni_CallObjectMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return jni_local_ref_obj(raw);
}
static jobject JNICALL jni_CallObjectMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return jni_local_ref_obj(raw);
}
static jobject JNICALL jni_CallObjectMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return jni_local_ref_obj(raw);
}
static jboolean JNICALL jni_CallBooleanMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jboolean)(raw != 0);
}
static jboolean JNICALL jni_CallBooleanMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jboolean)(raw != 0);
}
static jboolean JNICALL jni_CallBooleanMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return (jboolean)(raw != 0);
}
static jbyte JNICALL jni_CallByteMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jbyte)raw;
}
static jbyte JNICALL jni_CallByteMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jbyte)raw;
}
static jbyte JNICALL jni_CallByteMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return (jbyte)raw;
}
static jchar JNICALL jni_CallCharMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jchar)(raw & 0xffff);
}
static jchar JNICALL jni_CallCharMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jchar)(raw & 0xffff);
}
static jchar JNICALL jni_CallCharMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return (jchar)(raw & 0xffff);
}
static jshort JNICALL jni_CallShortMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jshort)raw;
}
static jshort JNICALL jni_CallShortMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jshort)raw;
}
static jshort JNICALL jni_CallShortMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return (jshort)raw;
}
static jint JNICALL jni_CallIntMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jint)raw;
}
static jint JNICALL jni_CallIntMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jint)raw;
}
static jint JNICALL jni_CallIntMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return (jint)raw;
}
static jlong JNICALL jni_CallLongMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jlong)raw;
}
static jlong JNICALL jni_CallLongMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return (jlong)raw;
}
static jlong JNICALL jni_CallLongMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return (jlong)raw;
}
static jfloat JNICALL jni_CallFloatMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return jni_i64_to_float(raw);
}
static jfloat JNICALL jni_CallFloatMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return jni_i64_to_float(raw);
}
static jfloat JNICALL jni_CallFloatMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return jni_i64_to_float(raw);
}
static jdouble JNICALL jni_CallDoubleMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return jni_i64_to_double(raw);
}
static jdouble JNICALL jni_CallDoubleMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);
  return jni_i64_to_double(raw);
}
static jdouble JNICALL jni_CallDoubleMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);
  return jni_i64_to_double(raw);
}
static void JNICALL jni_CallVoidMethod(JNIEnv *env, jobject obj, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);

}
static void JNICALL jni_CallVoidMethodV(JNIEnv *env, jobject obj, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, NULL, mid, vals, 0);

}
static void JNICALL jni_CallVoidMethodA(JNIEnv *env, jobject obj, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, NULL, mid, args, 0);

}
static jobject JNICALL jni_CallStaticObjectMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return jni_local_ref_obj(raw);
}
static jobject JNICALL jni_CallStaticObjectMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return jni_local_ref_obj(raw);
}
static jobject JNICALL jni_CallStaticObjectMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return jni_local_ref_obj(raw);
}
static jboolean JNICALL jni_CallStaticBooleanMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jboolean)(raw != 0);
}
static jboolean JNICALL jni_CallStaticBooleanMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jboolean)(raw != 0);
}
static jboolean JNICALL jni_CallStaticBooleanMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return (jboolean)(raw != 0);
}
static jbyte JNICALL jni_CallStaticByteMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jbyte)raw;
}
static jbyte JNICALL jni_CallStaticByteMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jbyte)raw;
}
static jbyte JNICALL jni_CallStaticByteMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return (jbyte)raw;
}
static jchar JNICALL jni_CallStaticCharMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jchar)(raw & 0xffff);
}
static jchar JNICALL jni_CallStaticCharMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jchar)(raw & 0xffff);
}
static jchar JNICALL jni_CallStaticCharMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return (jchar)(raw & 0xffff);
}
static jshort JNICALL jni_CallStaticShortMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jshort)raw;
}
static jshort JNICALL jni_CallStaticShortMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jshort)raw;
}
static jshort JNICALL jni_CallStaticShortMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return (jshort)raw;
}
static jint JNICALL jni_CallStaticIntMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jint)raw;
}
static jint JNICALL jni_CallStaticIntMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jint)raw;
}
static jint JNICALL jni_CallStaticIntMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return (jint)raw;
}
static jlong JNICALL jni_CallStaticLongMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jlong)raw;
}
static jlong JNICALL jni_CallStaticLongMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return (jlong)raw;
}
static jlong JNICALL jni_CallStaticLongMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return (jlong)raw;
}
static jfloat JNICALL jni_CallStaticFloatMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return jni_i64_to_float(raw);
}
static jfloat JNICALL jni_CallStaticFloatMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return jni_i64_to_float(raw);
}
static jfloat JNICALL jni_CallStaticFloatMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return jni_i64_to_float(raw);
}
static jdouble JNICALL jni_CallStaticDoubleMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return jni_i64_to_double(raw);
}
static jdouble JNICALL jni_CallStaticDoubleMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);
  return jni_i64_to_double(raw);
}
static jdouble JNICALL jni_CallStaticDoubleMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);
  return jni_i64_to_double(raw);
}
static void JNICALL jni_CallStaticVoidMethod(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);

}
static void JNICALL jni_CallStaticVoidMethodV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, vals, 1);

}
static void JNICALL jni_CallStaticVoidMethodA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common((jobject)clazz, clazz, mid, args, 1);

}
static jobject JNICALL jni_CallNonvirtualObjectMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return jni_local_ref_obj(raw);
}
static jobject JNICALL jni_CallNonvirtualObjectMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return jni_local_ref_obj(raw);
}
static jobject JNICALL jni_CallNonvirtualObjectMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return jni_local_ref_obj(raw);
}
static jboolean JNICALL jni_CallNonvirtualBooleanMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jboolean)(raw != 0);
}
static jboolean JNICALL jni_CallNonvirtualBooleanMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jboolean)(raw != 0);
}
static jboolean JNICALL jni_CallNonvirtualBooleanMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return (jboolean)(raw != 0);
}
static jbyte JNICALL jni_CallNonvirtualByteMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jbyte)raw;
}
static jbyte JNICALL jni_CallNonvirtualByteMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jbyte)raw;
}
static jbyte JNICALL jni_CallNonvirtualByteMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return (jbyte)raw;
}
static jchar JNICALL jni_CallNonvirtualCharMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jchar)(raw & 0xffff);
}
static jchar JNICALL jni_CallNonvirtualCharMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jchar)(raw & 0xffff);
}
static jchar JNICALL jni_CallNonvirtualCharMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return (jchar)(raw & 0xffff);
}
static jshort JNICALL jni_CallNonvirtualShortMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jshort)raw;
}
static jshort JNICALL jni_CallNonvirtualShortMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jshort)raw;
}
static jshort JNICALL jni_CallNonvirtualShortMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return (jshort)raw;
}
static jint JNICALL jni_CallNonvirtualIntMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jint)raw;
}
static jint JNICALL jni_CallNonvirtualIntMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jint)raw;
}
static jint JNICALL jni_CallNonvirtualIntMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return (jint)raw;
}
static jlong JNICALL jni_CallNonvirtualLongMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jlong)raw;
}
static jlong JNICALL jni_CallNonvirtualLongMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return (jlong)raw;
}
static jlong JNICALL jni_CallNonvirtualLongMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return (jlong)raw;
}
static jfloat JNICALL jni_CallNonvirtualFloatMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return jni_i64_to_float(raw);
}
static jfloat JNICALL jni_CallNonvirtualFloatMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return jni_i64_to_float(raw);
}
static jfloat JNICALL jni_CallNonvirtualFloatMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return jni_i64_to_float(raw);
}
static jdouble JNICALL jni_CallNonvirtualDoubleMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return jni_i64_to_double(raw);
}
static jdouble JNICALL jni_CallNonvirtualDoubleMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);
  return jni_i64_to_double(raw);
}
static jdouble JNICALL jni_CallNonvirtualDoubleMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);
  return jni_i64_to_double(raw);
}
static void JNICALL jni_CallNonvirtualVoidMethod(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, ...) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);

}
static void JNICALL jni_CallNonvirtualVoidMethodV(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, va_list ap) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  int64_t raw = jni_call_common(obj, clazz, mid, vals, 2);

}
static void JNICALL jni_CallNonvirtualVoidMethodA(JNIEnv *env, jobject obj, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  int64_t raw = jni_call_common(obj, clazz, mid, args, 2);

}

/* ------------------------------------------------- generated field access */

static jobject JNICALL jni_GetObjectField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return jni_local_ref_obj(slot);
}
static jboolean JNICALL jni_GetBooleanField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return (jboolean)(slot != 0);
}
static jbyte JNICALL jni_GetByteField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return (jbyte)slot;
}
static jchar JNICALL jni_GetCharField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return (jchar)(slot & 0xffff);
}
static jshort JNICALL jni_GetShortField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return (jshort)slot;
}
static jint JNICALL jni_GetIntField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return (jint)slot;
}
static jlong JNICALL jni_GetLongField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return (jlong)slot;
}
static jfloat JNICALL jni_GetFloatField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return jni_i64_to_float(slot);
}
static jdouble JNICALL jni_GetDoubleField(JNIEnv *env, jobject obj, jfieldID fid) {
  (void)env;
  int64_t slot = jni_field_slot(obj, NULL, fid, 0);
  return jni_i64_to_double(slot);
}
static void JNICALL jni_SetObjectField(JNIEnv *env, jobject obj, jfieldID fid, jobject val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)(intptr_t)jni_unwrap(val));
}
static void JNICALL jni_SetBooleanField(JNIEnv *env, jobject obj, jfieldID fid, jboolean val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)(val != 0));
}
static void JNICALL jni_SetByteField(JNIEnv *env, jobject obj, jfieldID fid, jbyte val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)(int8_t)val);
}
static void JNICALL jni_SetCharField(JNIEnv *env, jobject obj, jfieldID fid, jchar val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)(uint16_t)val);
}
static void JNICALL jni_SetShortField(JNIEnv *env, jobject obj, jfieldID fid, jshort val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)(int16_t)val);
}
static void JNICALL jni_SetIntField(JNIEnv *env, jobject obj, jfieldID fid, jint val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)(int32_t)val);
}
static void JNICALL jni_SetLongField(JNIEnv *env, jobject obj, jfieldID fid, jlong val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, (int64_t)val);
}
static void JNICALL jni_SetFloatField(JNIEnv *env, jobject obj, jfieldID fid, jfloat val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, jni_float_to_i64(val));
}
static void JNICALL jni_SetDoubleField(JNIEnv *env, jobject obj, jfieldID fid, jdouble val) {
  (void)env;
  jni_field_store(obj, NULL, fid, 0, jni_double_to_i64(val));
}
static jobject JNICALL jni_GetStaticObjectField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return jni_local_ref_obj(slot);
}
static jboolean JNICALL jni_GetStaticBooleanField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return (jboolean)(slot != 0);
}
static jbyte JNICALL jni_GetStaticByteField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return (jbyte)slot;
}
static jchar JNICALL jni_GetStaticCharField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return (jchar)(slot & 0xffff);
}
static jshort JNICALL jni_GetStaticShortField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return (jshort)slot;
}
static jint JNICALL jni_GetStaticIntField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return (jint)slot;
}
static jlong JNICALL jni_GetStaticLongField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return (jlong)slot;
}
static jfloat JNICALL jni_GetStaticFloatField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return jni_i64_to_float(slot);
}
static jdouble JNICALL jni_GetStaticDoubleField(JNIEnv *env, jclass clazz, jfieldID fid) {
  (void)env; (void)clazz;
  int64_t slot = jni_field_slot(NULL, clazz, fid, 1);
  return jni_i64_to_double(slot);
}
static void JNICALL jni_SetStaticObjectField(JNIEnv *env, jclass clazz, jfieldID fid, jobject val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)(intptr_t)jni_unwrap(val));
}
static void JNICALL jni_SetStaticBooleanField(JNIEnv *env, jclass clazz, jfieldID fid, jboolean val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)(val != 0));
}
static void JNICALL jni_SetStaticByteField(JNIEnv *env, jclass clazz, jfieldID fid, jbyte val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)(int8_t)val);
}
static void JNICALL jni_SetStaticCharField(JNIEnv *env, jclass clazz, jfieldID fid, jchar val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)(uint16_t)val);
}
static void JNICALL jni_SetStaticShortField(JNIEnv *env, jclass clazz, jfieldID fid, jshort val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)(int16_t)val);
}
static void JNICALL jni_SetStaticIntField(JNIEnv *env, jclass clazz, jfieldID fid, jint val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)(int32_t)val);
}
static void JNICALL jni_SetStaticLongField(JNIEnv *env, jclass clazz, jfieldID fid, jlong val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, (int64_t)val);
}
static void JNICALL jni_SetStaticFloatField(JNIEnv *env, jclass clazz, jfieldID fid, jfloat val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, jni_float_to_i64(val));
}
static void JNICALL jni_SetStaticDoubleField(JNIEnv *env, jclass clazz, jfieldID fid, jdouble val) {
  (void)env; (void)clazz;
  jni_field_store(NULL, clazz, fid, 1, jni_double_to_i64(val));
}

/* -------------------------------------------------- generated arrays */

static jbooleanArray JNICALL jni_NewBooleanArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jbooleanArray)jni_new_prim_array("[Z", len);
}
static jboolean *JNICALL jni_GetBooleanArrayElements(JNIEnv *env, jbooleanArray arr, jboolean *isCopy) {
  (void)env;
  return (jboolean *)jni_array_copy_out((jarray)arr, 1, isCopy);
}
static void JNICALL jni_ReleaseBooleanArrayElements(JNIEnv *env, jbooleanArray arr, jboolean *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 1, mode);
}
static void JNICALL jni_GetBooleanArrayRegion(JNIEnv *env, jbooleanArray arr, jsize start, jsize len, jboolean *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 1, (size_t)len * 1);
}
static void JNICALL jni_SetBooleanArrayRegion(JNIEnv *env, jbooleanArray arr, jsize start, jsize len, const jboolean *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 1, buf, (size_t)len * 1);
}
static jbyteArray JNICALL jni_NewByteArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jbyteArray)jni_new_prim_array("[B", len);
}
static jbyte *JNICALL jni_GetByteArrayElements(JNIEnv *env, jbyteArray arr, jboolean *isCopy) {
  (void)env;
  return (jbyte *)jni_array_copy_out((jarray)arr, 1, isCopy);
}
static void JNICALL jni_ReleaseByteArrayElements(JNIEnv *env, jbyteArray arr, jbyte *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 1, mode);
}
static void JNICALL jni_GetByteArrayRegion(JNIEnv *env, jbyteArray arr, jsize start, jsize len, jbyte *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 1, (size_t)len * 1);
}
static void JNICALL jni_SetByteArrayRegion(JNIEnv *env, jbyteArray arr, jsize start, jsize len, const jbyte *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 1, buf, (size_t)len * 1);
}
static jcharArray JNICALL jni_NewCharArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jcharArray)jni_new_prim_array("[C", len);
}
static jchar *JNICALL jni_GetCharArrayElements(JNIEnv *env, jcharArray arr, jboolean *isCopy) {
  (void)env;
  return (jchar *)jni_array_copy_out((jarray)arr, 2, isCopy);
}
static void JNICALL jni_ReleaseCharArrayElements(JNIEnv *env, jcharArray arr, jchar *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 2, mode);
}
static void JNICALL jni_GetCharArrayRegion(JNIEnv *env, jcharArray arr, jsize start, jsize len, jchar *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 2, (size_t)len * 2);
}
static void JNICALL jni_SetCharArrayRegion(JNIEnv *env, jcharArray arr, jsize start, jsize len, const jchar *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 2, buf, (size_t)len * 2);
}
static jshortArray JNICALL jni_NewShortArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jshortArray)jni_new_prim_array("[S", len);
}
static jshort *JNICALL jni_GetShortArrayElements(JNIEnv *env, jshortArray arr, jboolean *isCopy) {
  (void)env;
  return (jshort *)jni_array_copy_out((jarray)arr, 2, isCopy);
}
static void JNICALL jni_ReleaseShortArrayElements(JNIEnv *env, jshortArray arr, jshort *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 2, mode);
}
static void JNICALL jni_GetShortArrayRegion(JNIEnv *env, jshortArray arr, jsize start, jsize len, jshort *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 2, (size_t)len * 2);
}
static void JNICALL jni_SetShortArrayRegion(JNIEnv *env, jshortArray arr, jsize start, jsize len, const jshort *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 2, buf, (size_t)len * 2);
}
static jintArray JNICALL jni_NewIntArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jintArray)jni_new_prim_array("[I", len);
}
static jint *JNICALL jni_GetIntArrayElements(JNIEnv *env, jintArray arr, jboolean *isCopy) {
  (void)env;
  return (jint *)jni_array_copy_out((jarray)arr, 4, isCopy);
}
static void JNICALL jni_ReleaseIntArrayElements(JNIEnv *env, jintArray arr, jint *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 4, mode);
}
static void JNICALL jni_GetIntArrayRegion(JNIEnv *env, jintArray arr, jsize start, jsize len, jint *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 4, (size_t)len * 4);
}
static void JNICALL jni_SetIntArrayRegion(JNIEnv *env, jintArray arr, jsize start, jsize len, const jint *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 4, buf, (size_t)len * 4);
}
static jlongArray JNICALL jni_NewLongArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jlongArray)jni_new_prim_array("[J", len);
}
static jlong *JNICALL jni_GetLongArrayElements(JNIEnv *env, jlongArray arr, jboolean *isCopy) {
  (void)env;
  return (jlong *)jni_array_copy_out((jarray)arr, 8, isCopy);
}
static void JNICALL jni_ReleaseLongArrayElements(JNIEnv *env, jlongArray arr, jlong *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 8, mode);
}
static void JNICALL jni_GetLongArrayRegion(JNIEnv *env, jlongArray arr, jsize start, jsize len, jlong *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 8, (size_t)len * 8);
}
static void JNICALL jni_SetLongArrayRegion(JNIEnv *env, jlongArray arr, jsize start, jsize len, const jlong *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 8, buf, (size_t)len * 8);
}
static jfloatArray JNICALL jni_NewFloatArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jfloatArray)jni_new_prim_array("[F", len);
}
static jfloat *JNICALL jni_GetFloatArrayElements(JNIEnv *env, jfloatArray arr, jboolean *isCopy) {
  (void)env;
  return (jfloat *)jni_array_copy_out((jarray)arr, 4, isCopy);
}
static void JNICALL jni_ReleaseFloatArrayElements(JNIEnv *env, jfloatArray arr, jfloat *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 4, mode);
}
static void JNICALL jni_GetFloatArrayRegion(JNIEnv *env, jfloatArray arr, jsize start, jsize len, jfloat *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 4, (size_t)len * 4);
}
static void JNICALL jni_SetFloatArrayRegion(JNIEnv *env, jfloatArray arr, jsize start, jsize len, const jfloat *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 4, buf, (size_t)len * 4);
}
static jdoubleArray JNICALL jni_NewDoubleArray(JNIEnv *env, jsize len) {
  (void)env;
  return (jdoubleArray)jni_new_prim_array("[D", len);
}
static jdouble *JNICALL jni_GetDoubleArrayElements(JNIEnv *env, jdoubleArray arr, jboolean *isCopy) {
  (void)env;
  return (jdouble *)jni_array_copy_out((jarray)arr, 8, isCopy);
}
static void JNICALL jni_ReleaseDoubleArrayElements(JNIEnv *env, jdoubleArray arr, jdouble *elems, jint mode) {
  (void)env;
  jni_array_release((jarray)arr, elems, 8, mode);
}
static void JNICALL jni_GetDoubleArrayRegion(JNIEnv *env, jdoubleArray arr, jsize start, jsize len, jdouble *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(buf, jni_array_data((jarray)arr) + (size_t)start * 8, (size_t)len * 8);
}
static void JNICALL jni_SetDoubleArrayRegion(JNIEnv *env, jdoubleArray arr, jsize start, jsize len, const jdouble *buf) {
  (void)env;
  if (!jni_array_region_check((jarray)arr, start, len)) return;
  if (len > 0) memcpy(jni_array_data((jarray)arr) + (size_t)start * 8, buf, (size_t)len * 8);
}

/* --------------------------------------------------- remaining JNIEnv API */

static jint JNICALL jni_GetVersion(JNIEnv *env) {
  (void)env;
  return JC_JNI_VERSION_1_8;
}

static jclass JNICALL jni_DefineClass(JNIEnv *env, const char *name, jobject loader,
                                      const jbyte *buf, jsize len) {
  (void)env;
  if (len < 0) {
    jni_raise("java/lang/IllegalArgumentException", "negative class size");
    return NULL;
  }
  if (buf == NULL && len > 0) {
    jni_raise("java/lang/NullPointerException", "class bytes are null");
    return NULL;
  }
  int64_t loaderRaw = (int64_t)(intptr_t)jni_unwrap(loader);
  int64_t exc = 0;
  int64_t defined = jc_classloader_defineClass_jni(loaderRaw, name, (const uint8_t *)buf, len, &exc);
  if (exc != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  if (defined == 0) {
    jni_raise("java/lang/ClassFormatError", "could not define class");
    return NULL;
  }
  return (jclass)jni_new_local_raw((void *)(intptr_t)defined);
}

static jclass JNICALL jni_FindClass(JNIEnv *env, const char *name) {
  (void)env;
  if (name == NULL) return NULL;
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s", name);
    jni_raise("java/lang/NoClassDefFoundError", msg);
    return NULL;
  }
  int64_t exc = 0;
  if (jc_jni_ensure_class_caught(k, &exc) != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  return (jclass)jni_new_local_raw(k);
}

static jmethodID JNICALL jni_FromReflectedMethod(JNIEnv *env, jobject method) {
  (void)env;
  jc_class *cls = NULL;
  const char *name = NULL;
  const char *desc = NULL;
  int32_t is_field = 0;
  int32_t access = 0;
  if (jc_reflect_member_jni_info((int64_t)(intptr_t)jni_unwrap(method), &cls, &name, &desc,
                                 &is_field, &access) == 0 || is_field != 0) {
    return NULL;
  }
  return (jmethodID)(const void *)jni_find_method(cls, name, desc, -1);
}

static jfieldID JNICALL jni_FromReflectedField(JNIEnv *env, jobject field) {
  (void)env;
  jc_class *cls = NULL;
  const char *name = NULL;
  const char *desc = NULL;
  int32_t is_field = 0;
  int32_t access = 0;
  if (jc_reflect_member_jni_info((int64_t)(intptr_t)jni_unwrap(field), &cls, &name, &desc,
                                 &is_field, &access) == 0 || is_field == 0) {
    return NULL;
  }
  return (jfieldID)(const void *)jni_find_field(cls, name, desc, (access & 0x0008) != 0);
}

static jobject JNICALL jni_ToReflectedMethod(JNIEnv *env, jclass cls, jmethodID mid, jboolean isStatic) {
  (void)env; (void)isStatic;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  if (m == NULL) return NULL;
  jc_class *k = (jc_class *)jni_unwrap(cls);
  if (k == NULL) k = m->cls;
  int64_t member = jc_reflect_method_member(k, m->name, m->desc);
  if (member == 0) return NULL;
  return jni_new_local_raw((void *)(intptr_t)member);
}

static jobject JNICALL jni_ToReflectedField(JNIEnv *env, jclass cls, jfieldID fid, jboolean isStatic) {
  (void)env; (void)isStatic;
  const jc_jni_field *f = (const jc_jni_field *)(const void *)fid;
  if (f == NULL) return NULL;
  jc_class *k = (jc_class *)jni_unwrap(cls);
  if (k == NULL) k = f->cls;
  int64_t member = jc_reflect_field_member(k, f->name, f->desc);
  if (member == 0) return NULL;
  return jni_new_local_raw((void *)(intptr_t)member);
}

static jclass JNICALL jni_GetSuperclass(JNIEnv *env, jclass sub) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(sub);
  if (k == NULL) return NULL;
  if (k->kind == JC_KIND_PRIMITIVE || (k->access_flags & 0x0200) != 0) return NULL;
  if (k->super == NULL) return NULL;
  return (jclass)jni_new_local_raw(k->super);
}

static jboolean JNICALL jni_IsAssignableFrom(JNIEnv *env, jclass sub, jclass sup) {
  (void)env;
  jc_class *k_sub = (jc_class *)jni_unwrap(sub);
  jc_class *k_sup = (jc_class *)jni_unwrap(sup);
  if (k_sub == NULL || k_sup == NULL) return JNI_FALSE;
  return jc_class_isAssignableFrom(k_sup, k_sub) ? JNI_TRUE : JNI_FALSE;
}

static jint JNICALL jni_Throw(JNIEnv *env, jthrowable obj) {
  (void)env;
  void *raw = jni_unwrap(obj);
  if (raw == NULL) return JC_JNI_ERR;
  jni_state *st = jni_state_get();
  if (st != NULL) st->pending = (int64_t)(intptr_t)raw;
  return JC_JNI_OK;
}

static jint JNICALL jni_ThrowNew(JNIEnv *env, jclass clazz, const char *msg) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL) return JC_JNI_ERR;
  int64_t exc = jni_make_exception(k, msg);
  if (exc == 0) return JC_JNI_ERR;
  jni_state *st = jni_state_get();
  if (st != NULL) st->pending = exc;
  return JC_JNI_OK;
}

static jthrowable JNICALL jni_ExceptionOccurred(JNIEnv *env) {
  (void)env;
  jni_state *st = jni_state_get();
  if (st == NULL || st->pending == 0) return NULL;
  return (jthrowable)jni_local_ref_raw(st->pending);
}

static void JNICALL jni_ExceptionDescribe(JNIEnv *env) {
  (void)env;
  jni_state *st = jni_state_get();
  if (st == NULL || st->pending == 0) return;
  jc_throwable *t = (jc_throwable *)(intptr_t)st->pending;
  const char *cls = t->klass != NULL ? t->klass->name : "java/lang/Throwable";
  fprintf(stderr, "Exception: %s", cls);
  if (t->message != NULL) {
    char *msg = jni_utf8_from_jstring((jobject)(intptr_t)t->message);
    if (msg != NULL) {
      fprintf(stderr, ": %s", msg);
      free(msg);
    }
  }
  fputc('\n', stderr);
  st->pending = 0;
}

static void JNICALL jni_ExceptionClear(JNIEnv *env) {
  (void)env;
  jni_state *st = jni_state_get();
  if (st != NULL) st->pending = 0;
}

static void JNICALL jni_FatalError(JNIEnv *env, const char *msg) {
  (void)env;
  fprintf(stderr, "FATAL ERROR: %s\n", msg != NULL ? msg : "(null)");
  exit(1);
}

static jint JNICALL jni_PushLocalFrame(JNIEnv *env, jint capacity) {
  (void)env;
  if (capacity < 0) return JC_JNI_ENOMEM;
  return jni_local_push(capacity) ? JC_JNI_OK : JC_JNI_ENOMEM;
}

static jobject JNICALL jni_PopLocalFrame(JNIEnv *env, jobject result) {
  (void)env;
  return jni_local_pop(result);
}

static jobject JNICALL jni_NewGlobalRef(JNIEnv *env, jobject lobj) {
  (void)env;
  return jni_global_ref_new(lobj, 0);
}

static void JNICALL jni_DeleteGlobalRef(JNIEnv *env, jobject gref) {
  (void)env;
  jni_global_ref_delete(gref);
}

static void JNICALL jni_DeleteLocalRef(JNIEnv *env, jobject obj) {
  (void)env;
  jni_local_delete(obj);
}

static jboolean JNICALL jni_IsSameObject(JNIEnv *env, jobject obj1, jobject obj2) {
  (void)env;
  return jni_unwrap(obj1) == jni_unwrap(obj2) ? JNI_TRUE : JNI_FALSE;
}

static jobject JNICALL jni_NewLocalRef(JNIEnv *env, jobject ref) {
  (void)env;
  void *raw = jni_unwrap(ref);
  if (raw == NULL) return NULL;
  return jni_new_local_raw(raw);
}

static jint JNICALL jni_EnsureLocalCapacity(JNIEnv *env, jint capacity) {
  (void)env;
  return capacity >= 0 ? JC_JNI_OK : JC_JNI_EINVAL;
}

static jobject JNICALL jni_AllocObject(JNIEnv *env, jclass clazz) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL) return NULL;
  int64_t exc = 0;
  if (jc_jni_ensure_class_caught(k, &exc) != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  return jni_new_local_raw(jc_alloc(k));
}

static jobject JNICALL jni_NewObjectA(JNIEnv *env, jclass clazz, jmethodID mid, const jvalue *args) {
  (void)env;
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (m == NULL || k == NULL) return NULL;
  int64_t exc = 0;
  if (jc_jni_ensure_class_caught(k, &exc) != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  jobject o = jni_new_local_raw(jc_alloc(k));
  (void)jni_call_common(o, clazz, mid, args, 3);
  jni_state *st = jni_state_get();
  if (st != NULL && st->pending != 0) return NULL;
  return o;
}

static jobject JNICALL jni_NewObjectV(JNIEnv *env, jclass clazz, jmethodID mid, va_list ap) {
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  return jni_NewObjectA(env, clazz, mid, vals);
}

static jobject JNICALL jni_NewObject(JNIEnv *env, jclass clazz, jmethodID mid, ...) {
  const jc_jni_method *m = (const jc_jni_method *)(const void *)mid;
  jvalue vals[JC_JNI_MAX_ARGS];
  memset(vals, 0, sizeof vals);
  va_list ap;
  va_start(ap, mid);
  jni_read_va_args(m, ap, vals, JC_JNI_MAX_ARGS);
  va_end(ap);
  return jni_NewObjectA(env, clazz, mid, vals);
}

static jclass JNICALL jni_GetObjectClass(JNIEnv *env, jobject obj) {
  (void)env;
  void *raw = jni_unwrap(obj);
  if (raw == NULL) return NULL;
  jc_class *k = jc_class_of((int64_t)(intptr_t)raw);
  return (jclass)jni_new_local_raw(k);
}

static jboolean JNICALL jni_IsInstanceOf(JNIEnv *env, jobject obj, jclass clazz) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL) return JNI_FALSE;
  return jc_instanceof((int64_t)(intptr_t)jni_unwrap(obj), k) ? JNI_TRUE : JNI_FALSE;
}

static jmethodID JNICALL jni_GetMethodID(JNIEnv *env, jclass clazz, const char *name, const char *sig) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL || name == NULL || sig == NULL) return NULL;
  int64_t exc = 0;
  if (jc_jni_ensure_class_caught(k, &exc) != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  const jc_jni_method *m = jni_find_method(k, name, sig, 0);
  if (m == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s%s", name, sig);
    jni_raise("java/lang/NoSuchMethodError", msg);
    return NULL;
  }
  return (jmethodID)(const void *)m;
}

static jfieldID JNICALL jni_GetFieldID(JNIEnv *env, jclass clazz, const char *name, const char *sig) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL || name == NULL || sig == NULL) return NULL;
  const jc_jni_field *f = jni_find_field(k, name, sig, 0);
  if (f == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s:%s", name, sig);
    jni_raise("java/lang/NoSuchFieldError", msg);
    return NULL;
  }
  return (jfieldID)(const void *)f;
}

static jmethodID JNICALL jni_GetStaticMethodID(JNIEnv *env, jclass clazz, const char *name, const char *sig) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL || name == NULL || sig == NULL) return NULL;
  int64_t exc = 0;
  if (jc_jni_ensure_class_caught(k, &exc) != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  const jc_jni_method *m = jni_find_method(k, name, sig, 1);
  if (m == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s%s", name, sig);
    jni_raise("java/lang/NoSuchMethodError", msg);
    return NULL;
  }
  return (jmethodID)(const void *)m;
}

static jfieldID JNICALL jni_GetStaticFieldID(JNIEnv *env, jclass clazz, const char *name, const char *sig) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL || name == NULL || sig == NULL) return NULL;
  int64_t exc = 0;
  if (jc_jni_ensure_class_caught(k, &exc) != 0) {
    jni_set_pending(exc);
    return NULL;
  }
  const jc_jni_field *f = jni_find_field(k, name, sig, 1);
  if (f == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s:%s", name, sig);
    jni_raise("java/lang/NoSuchFieldError", msg);
    return NULL;
  }
  return (jfieldID)(const void *)f;
}

static jstring JNICALL jni_NewString(JNIEnv *env, const jchar *unicode, jsize len) {
  (void)env;
  if (unicode == NULL && len > 0) return NULL;
  return jni_new_string_utf16((const uint16_t *)unicode, len);
}

static jsize JNICALL jni_GetStringLength(JNIEnv *env, jstring str) {
  (void)env;
  jc_string *s = (jc_string *)jni_unwrap(str);
  if (s == NULL) return 0;
  return s->length;
}

static const jchar *JNICALL jni_GetStringChars(JNIEnv *env, jstring str, jboolean *isCopy) {
  (void)env;
  if (isCopy != NULL) *isCopy = JNI_FALSE;
  jc_string *s = (jc_string *)jni_unwrap(str);
  if (s == NULL) return NULL;
  return (const jchar *)s->chars;
}

static void JNICALL jni_ReleaseStringChars(JNIEnv *env, jstring str, const jchar *chars) {
  (void)env; (void)str; (void)chars;
}

static jstring JNICALL jni_NewStringUTF(JNIEnv *env, const char *utf) {
  (void)env;
  return jni_new_string_mutf8(utf);
}

static jsize JNICALL jni_GetStringUTFLength(JNIEnv *env, jstring str) {
  (void)env;
  jc_string *s = (jc_string *)jni_unwrap(str);
  if (s == NULL) return 0;
  return jni_mutf8_len(s->chars, s->length);
}

static const char *JNICALL jni_GetStringUTFChars(JNIEnv *env, jstring str, jboolean *isCopy) {
  (void)env;
  jc_string *s = (jc_string *)jni_unwrap(str);
  if (s == NULL) return NULL;
  int32_t len = 0;
  char *out = jni_mutf8_from_utf16(s->chars, s->length, &len);
  if (isCopy != NULL) *isCopy = JNI_TRUE;
  return out;
}

static void JNICALL jni_ReleaseStringUTFChars(JNIEnv *env, jstring str, const char *chars) {
  (void)env; (void)str;
  free((void *)chars);
}

static jsize JNICALL jni_GetArrayLength(JNIEnv *env, jarray array) {
  (void)env;
  return jni_array_len(array);
}

static jobjectArray JNICALL jni_NewObjectArray(JNIEnv *env, jsize len, jclass clazz, jobject init) {
  (void)env;
  if (len < 0) {
    jni_raise("java/lang/NegativeArraySizeException", "negative array size");
    return NULL;
  }
  jc_class *ck = (jc_class *)jni_unwrap(clazz);
  if (ck == NULL) return NULL;
  char name[1024];
  if (ck->name != NULL && ck->name[0] == '[') {
    snprintf(name, sizeof name, "[%s", ck->name);
  } else {
    snprintf(name, sizeof name, "[L%s;", ck->name != NULL ? ck->name : "java/lang/Object");
  }
  jc_class *ak = jc_class_for_name(name);
  if (ak == NULL) {
    jni_raise("java/lang/NoClassDefFoundError", name);
    return NULL;
  }
  jc_array *a = (jc_array *)jc_newarray(ak, len, 8);
  void *init_raw = jni_unwrap(init);
  for (int32_t i = 0; i < len; i++) {
    *(int64_t *)(a->data + (size_t)i * 8) = (int64_t)(intptr_t)init_raw;
  }
  return (jobjectArray)jni_new_local_raw(a);
}

static jobject JNICALL jni_GetObjectArrayElement(JNIEnv *env, jobjectArray array, jsize index) {
  (void)env;
  if (!jni_array_region_check((jarray)array, index, 1)) return NULL;
  int64_t v = *(int64_t *)(jni_array_data((jarray)array) + (size_t)index * 8);
  return jni_local_ref_obj(v);
}

static void JNICALL jni_SetObjectArrayElement(JNIEnv *env, jobjectArray array, jsize index, jobject val) {
  (void)env;
  if (!jni_array_region_check((jarray)array, index, 1)) return;
  void *raw = jni_unwrap(val);
  jc_array *a = (jc_array *)jni_unwrap((jarray)array);
  if (raw != NULL && a != NULL && a->klass != NULL && a->klass->component != NULL &&
      !jc_instanceof((int64_t)(intptr_t)raw, a->klass->component)) {
    jni_raise("java/lang/ArrayStoreException", "incompatible object array element");
    return;
  }
  *(int64_t *)(a->data + (size_t)index * 8) = (int64_t)(intptr_t)raw;
}

static jint JNICALL jni_RegisterNatives(JNIEnv *env, jclass clazz, const JNINativeMethod *methods, jint nMethods) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL || (methods == NULL && nMethods > 0) || nMethods < 0) {
    if (k == NULL) jni_raise("java/lang/NullPointerException", "null class");
    return JC_JNI_ERR;
  }
  for (jint i = 0; i < nMethods; i++) {
    const JNINativeMethod *m = &methods[i];
    if (m->name == NULL || m->signature == NULL) {
      jni_raise("java/lang/NoSuchMethodError", "invalid native method");
      return JC_JNI_ERR;
    }
    if (jni_find_method(k, m->name, m->signature, -1) == NULL) {
      char msg[512];
      snprintf(msg, sizeof msg, "%.240s%.200s", m->name, m->signature);
      jni_raise("java/lang/NoSuchMethodError", msg);
      return JC_JNI_ERR;
    }
  }
  pthread_mutex_lock(&g_jni_lib_lock);
  for (jint i = 0; i < nMethods; i++) {
    const JNINativeMethod *m = &methods[i];
    jni_registered_native *found = NULL;
    for (jni_registered_native *r = g_jni_registered; r != NULL; r = r->next) {
      if (jni_same_class(r->cls, k) && strcmp(r->name, m->name) == 0 &&
          strcmp(r->desc, m->signature) == 0) {
        found = r;
        break;
      }
    }
    if (found != NULL) {
      found->fn = m->fnPtr;
    } else {
      found = (jni_registered_native *)GC_MALLOC(sizeof *found);
      if (found == NULL) continue;
      memset(found, 0, sizeof *found);
      found->cls = k;
      found->name = jni_strdup(m->name);
      found->desc = jni_strdup(m->signature);
      found->fn = m->fnPtr;
      found->next = g_jni_registered;
      g_jni_registered = found;
    }
  }
  pthread_mutex_unlock(&g_jni_lib_lock);
  return JC_JNI_OK;
}

static jint JNICALL jni_UnregisterNatives(JNIEnv *env, jclass clazz) {
  (void)env;
  jc_class *k = (jc_class *)jni_unwrap(clazz);
  if (k == NULL) return JC_JNI_ERR;
  pthread_mutex_lock(&g_jni_lib_lock);
  for (jni_registered_native **pp = &g_jni_registered; *pp != NULL;) {
    if (jni_same_class((*pp)->cls, k)) {
      jni_registered_native *dead = *pp;
      *pp = dead->next;
      free(dead->name);
      free(dead->desc);
      GC_FREE(dead);
    } else {
      pp = &(*pp)->next;
    }
  }
  pthread_mutex_unlock(&g_jni_lib_lock);
  return JC_JNI_OK;
}

static jint JNICALL jni_MonitorEnter(JNIEnv *env, jobject obj) {
  (void)env;
  void *raw = jni_unwrap(obj);
  if (raw == NULL) return JC_JNI_ERR;
  jc_monitor_enter((int64_t)(intptr_t)raw);
  return JC_JNI_OK;
}

static jint JNICALL jni_MonitorExit(JNIEnv *env, jobject obj) {
  (void)env;
  void *raw = jni_unwrap(obj);
  if (raw == NULL) return JC_JNI_ERR;
  if (!jc_monitor_owned_by_current((int64_t)(intptr_t)raw)) {
    jni_raise("java/lang/IllegalMonitorStateException", "current thread is not owner");
    return JC_JNI_ERR;
  }
  jc_monitor_exit((int64_t)(intptr_t)raw);
  return JC_JNI_OK;
}

static jint JNICALL jni_GetJavaVM(JNIEnv *env, JavaVM **vm) {
  (void)env;
  if (vm == NULL) return JC_JNI_EINVAL;
  *vm = &g_java_vm_handle;
  return JC_JNI_OK;
}

static void JNICALL jni_GetStringRegion(JNIEnv *env, jstring str, jsize start, jsize len, jchar *buf) {
  (void)env;
  jc_string *s = (jc_string *)jni_unwrap(str);
  if (s == NULL) return;
  if (start < 0 || len < 0 || start + len > s->length) {
    jni_raise("java/lang/StringIndexOutOfBoundsException", "string region out of bounds");
    return;
  }
  if (len > 0) memcpy(buf, s->chars + start, sizeof(uint16_t) * (size_t)len);
}

static void JNICALL jni_GetStringUTFRegion(JNIEnv *env, jstring str, jsize start, jsize len, char *buf) {
  (void)env;
  jc_string *s = (jc_string *)jni_unwrap(str);
  if (s == NULL) return;
  if (start < 0 || len < 0 || start + len > s->length) {
    jni_raise("java/lang/StringIndexOutOfBoundsException", "string region out of bounds");
    return;
  }
  int32_t outlen = 0;
  char *tmp = jni_mutf8_from_utf16(s->chars + start, len, &outlen);
  if (tmp != NULL) {
    memcpy(buf, tmp, (size_t)outlen + 1);
    free(tmp);
  }
}

static void *JNICALL jni_GetPrimitiveArrayCritical(JNIEnv *env, jarray array, jboolean *isCopy) {
  (void)env;
  if (isCopy != NULL) *isCopy = JNI_FALSE;
  void *raw = jni_unwrap(array);
  if (raw == NULL) return NULL;
  jni_critical_push(raw);
  jc_jni_critical_enter();
  return jni_array_data(array);
}

static void JNICALL jni_ReleasePrimitiveArrayCritical(JNIEnv *env, jarray array, void *carray, jint mode) {
  (void)env; (void)carray; (void)mode;
  void *raw = jni_unwrap(array);
  jni_critical_remove(raw);
  jc_jni_critical_leave();
}

static const jchar *JNICALL jni_GetStringCritical(JNIEnv *env, jstring str, jboolean *isCopy) {
  (void)env;
  if (isCopy != NULL) *isCopy = JNI_FALSE;
  void *raw = jni_unwrap(str);
  if (raw == NULL) return NULL;
  jc_string *s = (jc_string *)raw;
  jni_critical_push(raw);
  jc_jni_critical_enter();
  return (const jchar *)s->chars;
}

static void JNICALL jni_ReleaseStringCritical(JNIEnv *env, jstring str, const jchar *cstring) {
  (void)env; (void)cstring;
  void *raw = jni_unwrap(str);
  jni_critical_remove(raw);
  jc_jni_critical_leave();
}

static jweak JNICALL jni_NewWeakGlobalRef(JNIEnv *env, jobject obj) {
  (void)env;
  return (jweak)jni_global_ref_new(obj, 1);
}

static void JNICALL jni_DeleteWeakGlobalRef(JNIEnv *env, jweak ref) {
  (void)env;
  jni_global_ref_delete(ref);
}

static jboolean JNICALL jni_ExceptionCheck(JNIEnv *env) {
  (void)env;
  jni_state *st = jni_state_get();
  return st != NULL && st->pending != 0 ? JNI_TRUE : JNI_FALSE;
}

static jobject JNICALL jni_NewDirectByteBuffer(JNIEnv *env, void *address, jlong capacity) {
  (void)env;
  if (capacity < 0 || capacity > 0x7fffffffLL) {
    jni_raise("java/lang/IllegalArgumentException", "direct buffer capacity out of range");
    return NULL;
  }
  int64_t bb = jc_bb_new_direct(address, capacity);
  return jni_new_local_raw((void *)(intptr_t)bb);
}

static void *JNICALL jni_GetDirectBufferAddress(JNIEnv *env, jobject buf) {
  (void)env;
  void *raw = jni_unwrap(buf);
  if (raw == NULL) return NULL;
  return jc_bb_direct_address((int64_t)(intptr_t)raw);
}

static jlong JNICALL jni_GetDirectBufferCapacity(JNIEnv *env, jobject buf) {
  (void)env;
  void *raw = jni_unwrap(buf);
  if (raw == NULL) return -1;
  return (jlong)jc_bb_direct_capacity((int64_t)(intptr_t)raw);
}

static jobjectRefType JNICALL jni_GetObjectRefType(JNIEnv *env, jobject obj) {
  (void)env;
  return jni_object_ref_type(obj);
}

static jobject JNICALL jni_GetModule(JNIEnv *env, jclass clazz) {
  (void)env; (void)clazz;
  return NULL;
}

static jboolean JNICALL jni_IsVirtualThread(JNIEnv *env, jobject obj) {
  (void)env; (void)obj;
  return JNI_FALSE;
}

/* ---------------------------------------------------------- JavaVM table */

static jint JNICALL jni_DestroyJavaVM(JavaVM *vm) { (void)vm; return JC_JNI_OK; }

static jint JNICALL jni_AttachCurrentThread(JavaVM *vm, void **penv, void *args) {
  (void)vm; (void)args;
#ifndef JC_NO_GC
  if (!tls_jni_gc_registered && !GC_thread_is_registered()) {
    struct GC_stack_base sb;
    if (GC_get_stack_base(&sb) == GC_SUCCESS &&
        GC_register_my_thread(&sb) == GC_SUCCESS) {
      tls_jni_gc_registered = 1;
    }
  }
#endif
  if (!jc_safepoint_current_registered()) {
    jc_safepoint_register_current();
    tls_jni_sp_registered = 1;
  }
  if (penv != NULL) *penv = (void *)&g_jni_env_handle;
  tls_jni_attached = 1;
  jni_state_get();
  return JC_JNI_OK;
}

static jint JNICALL jni_DetachCurrentThread(JavaVM *vm) {
  (void)vm;
  tls_jni_attached = 0;
  jni_state *st = tls_jni_state;
  if (st != NULL) {
    while (st->critical_count > 0) {
      st->critical_count--;
      jc_jni_critical_leave();
    }
    while (st->frame != NULL) {
      jni_local_frame *f = st->frame;
      st->frame = f->prev;
      jni_frame_free(f);
    }
    pthread_mutex_lock(&g_jni_ref_lock);
    for (jni_state **pp = &g_jni_states; *pp != NULL; pp = &(*pp)->all_next) {
      if (*pp == st) {
        *pp = st->all_next;
        break;
      }
    }
    pthread_mutex_unlock(&g_jni_ref_lock);
    tls_jni_state = NULL;
    GC_FREE(st);
  }
  if (tls_jni_sp_registered) {
    tls_jni_sp_registered = 0;
    jc_safepoint_unregister_current();
  }
#ifndef JC_NO_GC
  if (tls_jni_gc_registered) {
    tls_jni_gc_registered = 0;
    GC_unregister_my_thread();
  }
#endif
  return JC_JNI_OK;
}

#ifdef JC_DEBUG
extern void *jc_jvmti_get_env_initialized(void);
#endif
static jint JNICALL jni_GetEnv(JavaVM *vm, void **penv, jint version) {
  (void)vm;
  if (penv == NULL) return JC_JNI_EINVAL;
#ifdef JC_DEBUG
  if ((version & 0x70000000) == 0x30000000) {
    *penv = jc_jvmti_get_env_initialized();
    return *penv != NULL ? JC_JNI_OK : JC_JNI_ERR;
  }
#endif
  if (version < JC_JNI_VERSION_1_1 || version > 0x00150000) return JC_JNI_EVERSION;
  if (!tls_jni_attached) {
    *penv = NULL;
    return JC_JNI_EDETACHED;
  }
  *penv = (void *)&g_jni_env_handle;
  return JC_JNI_OK;
}

static jint JNICALL jni_AttachCurrentThreadAsDaemon(JavaVM *vm, void **penv, void *args) {
  return jni_AttachCurrentThread(vm, penv, args);
}

static const struct JNIInvokeInterface_ g_jni_vm_table = {
  NULL, NULL, NULL,
  jni_DestroyJavaVM,
  jni_AttachCurrentThread,
  jni_DetachCurrentThread,
  jni_GetEnv,
  jni_AttachCurrentThreadAsDaemon
};


static const struct JNINativeInterface_ g_jni_native_table = {
  .GetVersion = jni_GetVersion,
  .DefineClass = jni_DefineClass,
  .FindClass = jni_FindClass,
  .FromReflectedMethod = jni_FromReflectedMethod,
  .FromReflectedField = jni_FromReflectedField,
  .ToReflectedMethod = jni_ToReflectedMethod,
  .GetSuperclass = jni_GetSuperclass,
  .IsAssignableFrom = jni_IsAssignableFrom,
  .ToReflectedField = jni_ToReflectedField,
  .Throw = jni_Throw,
  .ThrowNew = jni_ThrowNew,
  .ExceptionOccurred = jni_ExceptionOccurred,
  .ExceptionDescribe = jni_ExceptionDescribe,
  .ExceptionClear = jni_ExceptionClear,
  .FatalError = jni_FatalError,
  .PushLocalFrame = jni_PushLocalFrame,
  .PopLocalFrame = jni_PopLocalFrame,
  .NewGlobalRef = jni_NewGlobalRef,
  .DeleteGlobalRef = jni_DeleteGlobalRef,
  .DeleteLocalRef = jni_DeleteLocalRef,
  .IsSameObject = jni_IsSameObject,
  .NewLocalRef = jni_NewLocalRef,
  .EnsureLocalCapacity = jni_EnsureLocalCapacity,
  .AllocObject = jni_AllocObject,
  .NewObject = jni_NewObject,
  .NewObjectV = jni_NewObjectV,
  .NewObjectA = jni_NewObjectA,
  .GetObjectClass = jni_GetObjectClass,
  .IsInstanceOf = jni_IsInstanceOf,
  .GetMethodID = jni_GetMethodID,
  .CallObjectMethod = jni_CallObjectMethod,
  .CallObjectMethodV = jni_CallObjectMethodV,
  .CallObjectMethodA = jni_CallObjectMethodA,
  .CallBooleanMethod = jni_CallBooleanMethod,
  .CallBooleanMethodV = jni_CallBooleanMethodV,
  .CallBooleanMethodA = jni_CallBooleanMethodA,
  .CallByteMethod = jni_CallByteMethod,
  .CallByteMethodV = jni_CallByteMethodV,
  .CallByteMethodA = jni_CallByteMethodA,
  .CallCharMethod = jni_CallCharMethod,
  .CallCharMethodV = jni_CallCharMethodV,
  .CallCharMethodA = jni_CallCharMethodA,
  .CallShortMethod = jni_CallShortMethod,
  .CallShortMethodV = jni_CallShortMethodV,
  .CallShortMethodA = jni_CallShortMethodA,
  .CallIntMethod = jni_CallIntMethod,
  .CallIntMethodV = jni_CallIntMethodV,
  .CallIntMethodA = jni_CallIntMethodA,
  .CallLongMethod = jni_CallLongMethod,
  .CallLongMethodV = jni_CallLongMethodV,
  .CallLongMethodA = jni_CallLongMethodA,
  .CallFloatMethod = jni_CallFloatMethod,
  .CallFloatMethodV = jni_CallFloatMethodV,
  .CallFloatMethodA = jni_CallFloatMethodA,
  .CallDoubleMethod = jni_CallDoubleMethod,
  .CallDoubleMethodV = jni_CallDoubleMethodV,
  .CallDoubleMethodA = jni_CallDoubleMethodA,
  .CallVoidMethod = jni_CallVoidMethod,
  .CallVoidMethodV = jni_CallVoidMethodV,
  .CallVoidMethodA = jni_CallVoidMethodA,
  .CallNonvirtualObjectMethod = jni_CallNonvirtualObjectMethod,
  .CallNonvirtualObjectMethodV = jni_CallNonvirtualObjectMethodV,
  .CallNonvirtualObjectMethodA = jni_CallNonvirtualObjectMethodA,
  .CallNonvirtualBooleanMethod = jni_CallNonvirtualBooleanMethod,
  .CallNonvirtualBooleanMethodV = jni_CallNonvirtualBooleanMethodV,
  .CallNonvirtualBooleanMethodA = jni_CallNonvirtualBooleanMethodA,
  .CallNonvirtualByteMethod = jni_CallNonvirtualByteMethod,
  .CallNonvirtualByteMethodV = jni_CallNonvirtualByteMethodV,
  .CallNonvirtualByteMethodA = jni_CallNonvirtualByteMethodA,
  .CallNonvirtualCharMethod = jni_CallNonvirtualCharMethod,
  .CallNonvirtualCharMethodV = jni_CallNonvirtualCharMethodV,
  .CallNonvirtualCharMethodA = jni_CallNonvirtualCharMethodA,
  .CallNonvirtualShortMethod = jni_CallNonvirtualShortMethod,
  .CallNonvirtualShortMethodV = jni_CallNonvirtualShortMethodV,
  .CallNonvirtualShortMethodA = jni_CallNonvirtualShortMethodA,
  .CallNonvirtualIntMethod = jni_CallNonvirtualIntMethod,
  .CallNonvirtualIntMethodV = jni_CallNonvirtualIntMethodV,
  .CallNonvirtualIntMethodA = jni_CallNonvirtualIntMethodA,
  .CallNonvirtualLongMethod = jni_CallNonvirtualLongMethod,
  .CallNonvirtualLongMethodV = jni_CallNonvirtualLongMethodV,
  .CallNonvirtualLongMethodA = jni_CallNonvirtualLongMethodA,
  .CallNonvirtualFloatMethod = jni_CallNonvirtualFloatMethod,
  .CallNonvirtualFloatMethodV = jni_CallNonvirtualFloatMethodV,
  .CallNonvirtualFloatMethodA = jni_CallNonvirtualFloatMethodA,
  .CallNonvirtualDoubleMethod = jni_CallNonvirtualDoubleMethod,
  .CallNonvirtualDoubleMethodV = jni_CallNonvirtualDoubleMethodV,
  .CallNonvirtualDoubleMethodA = jni_CallNonvirtualDoubleMethodA,
  .CallNonvirtualVoidMethod = jni_CallNonvirtualVoidMethod,
  .CallNonvirtualVoidMethodV = jni_CallNonvirtualVoidMethodV,
  .CallNonvirtualVoidMethodA = jni_CallNonvirtualVoidMethodA,
  .GetFieldID = jni_GetFieldID,
  .GetObjectField = jni_GetObjectField,
  .GetBooleanField = jni_GetBooleanField,
  .GetByteField = jni_GetByteField,
  .GetCharField = jni_GetCharField,
  .GetShortField = jni_GetShortField,
  .GetIntField = jni_GetIntField,
  .GetLongField = jni_GetLongField,
  .GetFloatField = jni_GetFloatField,
  .GetDoubleField = jni_GetDoubleField,
  .SetObjectField = jni_SetObjectField,
  .SetBooleanField = jni_SetBooleanField,
  .SetByteField = jni_SetByteField,
  .SetCharField = jni_SetCharField,
  .SetShortField = jni_SetShortField,
  .SetIntField = jni_SetIntField,
  .SetLongField = jni_SetLongField,
  .SetFloatField = jni_SetFloatField,
  .SetDoubleField = jni_SetDoubleField,
  .GetStaticMethodID = jni_GetStaticMethodID,
  .CallStaticObjectMethod = jni_CallStaticObjectMethod,
  .CallStaticObjectMethodV = jni_CallStaticObjectMethodV,
  .CallStaticObjectMethodA = jni_CallStaticObjectMethodA,
  .CallStaticBooleanMethod = jni_CallStaticBooleanMethod,
  .CallStaticBooleanMethodV = jni_CallStaticBooleanMethodV,
  .CallStaticBooleanMethodA = jni_CallStaticBooleanMethodA,
  .CallStaticByteMethod = jni_CallStaticByteMethod,
  .CallStaticByteMethodV = jni_CallStaticByteMethodV,
  .CallStaticByteMethodA = jni_CallStaticByteMethodA,
  .CallStaticCharMethod = jni_CallStaticCharMethod,
  .CallStaticCharMethodV = jni_CallStaticCharMethodV,
  .CallStaticCharMethodA = jni_CallStaticCharMethodA,
  .CallStaticShortMethod = jni_CallStaticShortMethod,
  .CallStaticShortMethodV = jni_CallStaticShortMethodV,
  .CallStaticShortMethodA = jni_CallStaticShortMethodA,
  .CallStaticIntMethod = jni_CallStaticIntMethod,
  .CallStaticIntMethodV = jni_CallStaticIntMethodV,
  .CallStaticIntMethodA = jni_CallStaticIntMethodA,
  .CallStaticLongMethod = jni_CallStaticLongMethod,
  .CallStaticLongMethodV = jni_CallStaticLongMethodV,
  .CallStaticLongMethodA = jni_CallStaticLongMethodA,
  .CallStaticFloatMethod = jni_CallStaticFloatMethod,
  .CallStaticFloatMethodV = jni_CallStaticFloatMethodV,
  .CallStaticFloatMethodA = jni_CallStaticFloatMethodA,
  .CallStaticDoubleMethod = jni_CallStaticDoubleMethod,
  .CallStaticDoubleMethodV = jni_CallStaticDoubleMethodV,
  .CallStaticDoubleMethodA = jni_CallStaticDoubleMethodA,
  .CallStaticVoidMethod = jni_CallStaticVoidMethod,
  .CallStaticVoidMethodV = jni_CallStaticVoidMethodV,
  .CallStaticVoidMethodA = jni_CallStaticVoidMethodA,
  .GetStaticFieldID = jni_GetStaticFieldID,
  .GetStaticObjectField = jni_GetStaticObjectField,
  .GetStaticBooleanField = jni_GetStaticBooleanField,
  .GetStaticByteField = jni_GetStaticByteField,
  .GetStaticCharField = jni_GetStaticCharField,
  .GetStaticShortField = jni_GetStaticShortField,
  .GetStaticIntField = jni_GetStaticIntField,
  .GetStaticLongField = jni_GetStaticLongField,
  .GetStaticFloatField = jni_GetStaticFloatField,
  .GetStaticDoubleField = jni_GetStaticDoubleField,
  .SetStaticObjectField = jni_SetStaticObjectField,
  .SetStaticBooleanField = jni_SetStaticBooleanField,
  .SetStaticByteField = jni_SetStaticByteField,
  .SetStaticCharField = jni_SetStaticCharField,
  .SetStaticShortField = jni_SetStaticShortField,
  .SetStaticIntField = jni_SetStaticIntField,
  .SetStaticLongField = jni_SetStaticLongField,
  .SetStaticFloatField = jni_SetStaticFloatField,
  .SetStaticDoubleField = jni_SetStaticDoubleField,
  .NewString = jni_NewString,
  .GetStringLength = jni_GetStringLength,
  .GetStringChars = jni_GetStringChars,
  .ReleaseStringChars = jni_ReleaseStringChars,
  .NewStringUTF = jni_NewStringUTF,
  .GetStringUTFLength = jni_GetStringUTFLength,
  .GetStringUTFChars = jni_GetStringUTFChars,
  .ReleaseStringUTFChars = jni_ReleaseStringUTFChars,
  .GetArrayLength = jni_GetArrayLength,
  .NewObjectArray = jni_NewObjectArray,
  .GetObjectArrayElement = jni_GetObjectArrayElement,
  .SetObjectArrayElement = jni_SetObjectArrayElement,
  .NewBooleanArray = jni_NewBooleanArray,
  .NewByteArray = jni_NewByteArray,
  .NewCharArray = jni_NewCharArray,
  .NewShortArray = jni_NewShortArray,
  .NewIntArray = jni_NewIntArray,
  .NewLongArray = jni_NewLongArray,
  .NewFloatArray = jni_NewFloatArray,
  .NewDoubleArray = jni_NewDoubleArray,
  .GetBooleanArrayElements = jni_GetBooleanArrayElements,
  .GetByteArrayElements = jni_GetByteArrayElements,
  .GetCharArrayElements = jni_GetCharArrayElements,
  .GetShortArrayElements = jni_GetShortArrayElements,
  .GetIntArrayElements = jni_GetIntArrayElements,
  .GetLongArrayElements = jni_GetLongArrayElements,
  .GetFloatArrayElements = jni_GetFloatArrayElements,
  .GetDoubleArrayElements = jni_GetDoubleArrayElements,
  .ReleaseBooleanArrayElements = jni_ReleaseBooleanArrayElements,
  .ReleaseByteArrayElements = jni_ReleaseByteArrayElements,
  .ReleaseCharArrayElements = jni_ReleaseCharArrayElements,
  .ReleaseShortArrayElements = jni_ReleaseShortArrayElements,
  .ReleaseIntArrayElements = jni_ReleaseIntArrayElements,
  .ReleaseLongArrayElements = jni_ReleaseLongArrayElements,
  .ReleaseFloatArrayElements = jni_ReleaseFloatArrayElements,
  .ReleaseDoubleArrayElements = jni_ReleaseDoubleArrayElements,
  .GetBooleanArrayRegion = jni_GetBooleanArrayRegion,
  .GetByteArrayRegion = jni_GetByteArrayRegion,
  .GetCharArrayRegion = jni_GetCharArrayRegion,
  .GetShortArrayRegion = jni_GetShortArrayRegion,
  .GetIntArrayRegion = jni_GetIntArrayRegion,
  .GetLongArrayRegion = jni_GetLongArrayRegion,
  .GetFloatArrayRegion = jni_GetFloatArrayRegion,
  .GetDoubleArrayRegion = jni_GetDoubleArrayRegion,
  .SetBooleanArrayRegion = jni_SetBooleanArrayRegion,
  .SetByteArrayRegion = jni_SetByteArrayRegion,
  .SetCharArrayRegion = jni_SetCharArrayRegion,
  .SetShortArrayRegion = jni_SetShortArrayRegion,
  .SetIntArrayRegion = jni_SetIntArrayRegion,
  .SetLongArrayRegion = jni_SetLongArrayRegion,
  .SetFloatArrayRegion = jni_SetFloatArrayRegion,
  .SetDoubleArrayRegion = jni_SetDoubleArrayRegion,
  .RegisterNatives = jni_RegisterNatives,
  .UnregisterNatives = jni_UnregisterNatives,
  .MonitorEnter = jni_MonitorEnter,
  .MonitorExit = jni_MonitorExit,
  .GetJavaVM = jni_GetJavaVM,
  .GetStringRegion = jni_GetStringRegion,
  .GetStringUTFRegion = jni_GetStringUTFRegion,
  .GetPrimitiveArrayCritical = jni_GetPrimitiveArrayCritical,
  .ReleasePrimitiveArrayCritical = jni_ReleasePrimitiveArrayCritical,
  .GetStringCritical = jni_GetStringCritical,
  .ReleaseStringCritical = jni_ReleaseStringCritical,
  .NewWeakGlobalRef = jni_NewWeakGlobalRef,
  .DeleteWeakGlobalRef = jni_DeleteWeakGlobalRef,
  .ExceptionCheck = jni_ExceptionCheck,
  .NewDirectByteBuffer = jni_NewDirectByteBuffer,
  .GetDirectBufferAddress = jni_GetDirectBufferAddress,
  .GetDirectBufferCapacity = jni_GetDirectBufferCapacity,
  .GetObjectRefType = jni_GetObjectRefType,
  .GetModule = jni_GetModule,
  .IsVirtualThread = jni_IsVirtualThread,
};

static JNIEnv g_jni_env_handle = &g_jni_native_table;
static JavaVM g_java_vm_handle = &g_jni_vm_table;

#ifdef JC_DEBUG
JNIEnv *jc_jni_current_env(void) {
  tls_jni_attached = 1;
  jni_state_get();
  return &g_jni_env_handle;
}
JavaVM *jc_jni_vm(void) { return &g_java_vm_handle; }
#endif

/* ----------------------------------------------------- invocation API */

JC_JNI_EXPORT jint JNICALL JNI_GetDefaultJavaVMInitArgs(void *args) {
  if (args == NULL) return JC_JNI_EINVAL;
  JavaVMInitArgs *init = (JavaVMInitArgs *)args;
  if (init->version < JC_JNI_VERSION_1_1 || init->version > 0x00150000) {
    return JC_JNI_EVERSION;
  }
  return JC_JNI_OK;
}

JC_JNI_EXPORT jint JNICALL JNI_GetCreatedJavaVMs(JavaVM **vmBuf, jsize bufLen, jsize *nVMs) {
  if (nVMs != NULL) *nVMs = 1;
  if (vmBuf != NULL && bufLen >= 1) vmBuf[0] = &g_java_vm_handle;
  return JC_JNI_OK;
}

JC_JNI_EXPORT jint JNICALL JNI_CreateJavaVM(JavaVM **pvm, void **penv, void *args) {
  if (args != NULL) {
    JavaVMInitArgs *init = (JavaVMInitArgs *)args;
    if (init->version < JC_JNI_VERSION_1_1 || init->version > 0x00150000) {
      return JC_JNI_EVERSION;
    }
  }
  if (pvm != NULL) *pvm = &g_java_vm_handle;
  if (penv != NULL) *penv = (void *)&g_jni_env_handle;
  tls_jni_attached = 1;
  jni_state_get();
  return JC_JNI_OK;
}
