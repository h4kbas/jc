/* java.lang.instrument runtime: agent instrumentation, class-file
 * transformers, redefinition and retransformation hooks. */
#include "jc.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct InstrTransformer {
  int64_t obj;
  int32_t can_retransform;
  struct InstrTransformer *next;
} InstrTransformer;

typedef struct InstrSnap {
  int64_t obj;
  int32_t can_retransform;
} InstrSnap;

static InstrTransformer *g_transformers;
static InstrTransformer *g_transformers_tail;
static pthread_mutex_t g_instr_mu = PTHREAD_MUTEX_INITIALIZER;
static int64_t g_instrumentation_obj;

static void inst_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static char *inst_utf8(int64_t s) {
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

static int64_t inst_str(const char *s) {
  return jc_string_from_utf8(s != NULL ? s : "", (int32_t)strlen(s != NULL ? s : ""));
}

int32_t jc_instrument_has_transformers(void) {
  pthread_mutex_lock(&g_instr_mu);
  int32_t has = g_transformers != NULL;
  pthread_mutex_unlock(&g_instr_mu);
  return has;
}

int64_t jc_instrument_create(void) {
  if (g_instrumentation_obj != 0) return g_instrumentation_obj;
  jc_class *k = jc_class_for_name("sun/instrument/InstrumentationImpl");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  g_instrumentation_obj = (int64_t)(intptr_t)o;
  return g_instrumentation_obj;
}

void jc_instrument_add_transformer(int64_t self, int64_t transformer, int32_t can_retransform) {
  (void)self;
  if (transformer == 0) jc_throw_null();
  pthread_mutex_lock(&g_instr_mu);
  for (InstrTransformer *t = g_transformers; t != NULL; t = t->next) {
    if (t->obj == transformer) {
      if (can_retransform) t->can_retransform = 1;
      pthread_mutex_unlock(&g_instr_mu);
      return;
    }
  }
  InstrTransformer *t = (InstrTransformer *)GC_MALLOC(sizeof(InstrTransformer));
  memset(t, 0, sizeof *t);
  t->obj = transformer;
  t->can_retransform = can_retransform ? 1 : 0;
  if (g_transformers_tail != NULL) g_transformers_tail->next = t;
  else g_transformers = t;
  g_transformers_tail = t;
  pthread_mutex_unlock(&g_instr_mu);
}

void jc_instrument_add_transformer1(int64_t self, int64_t transformer) {
  jc_instrument_add_transformer(self, transformer, 0);
}

int32_t jc_instrument_remove_transformer(int64_t self, int64_t transformer) {
  (void)self;
  if (transformer == 0) return 0;
  pthread_mutex_lock(&g_instr_mu);
  InstrTransformer *prev = NULL;
  InstrTransformer *t = g_transformers;
  while (t != NULL && t->obj != transformer) {
    prev = t;
    t = t->next;
  }
  int32_t removed = t != NULL;
  if (t != NULL) {
    if (prev != NULL) prev->next = t->next;
    else g_transformers = t->next;
    if (g_transformers_tail == t) g_transformers_tail = prev;
  }
  pthread_mutex_unlock(&g_instr_mu);
  return removed;
}

int32_t jc_instrument_is_retransform_supported(int64_t self) { (void)self; return 1; }
int32_t jc_instrument_is_redefine_supported(int64_t self) { (void)self; return 1; }
int32_t jc_instrument_is_native_prefix_supported(int64_t self) { (void)self; return 0; }

static int32_t peek_class_name(const uint8_t *data, int32_t len, char *out, size_t cap) {
  if (data == NULL || len < 10 || out == NULL || cap == 0) return 0;
  if (!(data[0] == 0xCA && data[1] == 0xFE && data[2] == 0xBA && data[3] == 0xBE)) return 0;
  int32_t pos = 8;
  uint16_t cp_count = (uint16_t)((data[pos] << 8) | data[pos + 1]);
  pos += 2;
  if (cp_count == 0) return 0;
  uint8_t *tags = (uint8_t *)calloc((size_t)cp_count, 1);
  uint16_t *a = (uint16_t *)calloc((size_t)cp_count, sizeof(uint16_t));
  const uint8_t **utf = (const uint8_t **)calloc((size_t)cp_count, sizeof(uint8_t *));
  uint16_t *ulen = (uint16_t *)calloc((size_t)cp_count, sizeof(uint16_t));
  if (tags == NULL || a == NULL || utf == NULL || ulen == NULL) {
    free(tags); free(a); free(utf); free(ulen);
    return 0;
  }
  int32_t ok = 1;
  for (int32_t i = 1; i < (int32_t)cp_count && ok; i++) {
    if (pos >= len) { ok = 0; break; }
    uint8_t tag = data[pos++];
    tags[i] = tag;
    if (tag == 1) {
      if (pos + 2 > len) { ok = 0; break; }
      uint16_t n = (uint16_t)((data[pos] << 8) | data[pos + 1]);
      pos += 2;
      if (pos + n > len) { ok = 0; break; }
      utf[i] = data + pos;
      ulen[i] = n;
      pos += n;
    } else if (tag == 3 || tag == 4) {
      pos += 4;
    } else if (tag == 5 || tag == 6) {
      pos += 8;
      i++;
    } else if (tag == 7 || tag == 8 || tag == 16 || tag == 19 || tag == 20) {
      if (pos + 2 > len) { ok = 0; break; }
      a[i] = (uint16_t)((data[pos] << 8) | data[pos + 1]);
      pos += 2;
    } else if (tag == 9 || tag == 10 || tag == 11 || tag == 12 || tag == 17 || tag == 18) {
      if (pos + 4 > len) { ok = 0; break; }
      pos += 4;
    } else if (tag == 15) {
      if (pos + 3 > len) { ok = 0; break; }
      pos += 3;
    } else {
      ok = 0;
      break;
    }
    if (pos > len) ok = 0;
  }
  if (ok && pos + 6 <= len) {
    pos += 2; /* access_flags */
    uint16_t this_class = (uint16_t)((data[pos] << 8) | data[pos + 1]);
    if (this_class > 0 && this_class < cp_count && tags[this_class] == 7) {
      uint16_t ni = a[this_class];
      if (ni > 0 && ni < cp_count && tags[ni] == 1 && utf[ni] != NULL) {
        size_t n = ulen[ni];
        if (n >= cap) n = cap - 1;
        memcpy(out, utf[ni], n);
        out[n] = '\0';
        ok = 1;
      } else {
        ok = 0;
      }
    } else {
      ok = 0;
    }
  } else {
    ok = 0;
  }
  free(tags); free(a); free(utf); free(ulen);
  return ok;
}

uint8_t *jc_instrument_transform_raw(int64_t loader, const char *internal_name,
                                     jc_class *class_being_redefined,
                                     int32_t retransform, const uint8_t *src,
                                     int32_t src_len, int32_t *out_len) {
  if (out_len != NULL) *out_len = src_len;
  if (src == NULL || src_len <= 0) return (uint8_t *)src;

#ifdef JC_DEBUG
  const uint8_t *base = src;
  int32_t base_len = src_len;
  uint8_t *jvmti_out = NULL;
  if (jc_jvmti_has_class_hook()) {
    int32_t jl = src_len;
    uint8_t *jb = jc_jvmti_transform_raw(loader, internal_name, class_being_redefined,
                                         src, src_len, &jl);
    if (jb != NULL && jb != src && jl > 0) {
      jvmti_out = jb;
      base = jb;
      base_len = jl;
    }
  }
#endif

  pthread_mutex_lock(&g_instr_mu);
  int32_t count = 0;
  for (InstrTransformer *t = g_transformers; t != NULL; t = t->next) {
    if (retransform && !t->can_retransform) continue;
    count++;
  }
  InstrSnap *snap = NULL;
  if (count > 0) {
    snap = (InstrSnap *)GC_MALLOC(sizeof(InstrSnap) * (size_t)count);
    int32_t i = 0;
    for (InstrTransformer *t = g_transformers; t != NULL; t = t->next) {
      if (retransform && !t->can_retransform) continue;
      snap[i].obj = t->obj;
      snap[i].can_retransform = t->can_retransform;
      i++;
    }
  }
  pthread_mutex_unlock(&g_instr_mu);
  if (count == 0) {
#ifdef JC_DEBUG
    if (jvmti_out != NULL) {
      if (out_len != NULL) *out_len = base_len;
      return jvmti_out;
    }
#endif
    return (uint8_t *)src;
  }

  char namebuf[512];
  const char *iname = internal_name;
  if (iname == NULL || iname[0] == '\0') {
    if (peek_class_name(src, src_len, namebuf, sizeof namebuf)) iname = namebuf;
    else iname = "";
  }
  char dotted[512];
  size_t dn = 0;
  for (size_t i = 0; iname[i] != 0 && dn + 1 < sizeof dotted; i++) {
    dotted[dn++] = iname[i] == '/' ? '.' : iname[i];
  }
  dotted[dn] = '\0';

#ifdef JC_DEBUG
  const uint8_t *cur = base;
  int32_t cur_len = base_len;
  uint8_t *owned = jvmti_out;
#else
  const uint8_t *cur = src;
  int32_t cur_len = src_len;
  uint8_t *owned = NULL;
#endif
  static const char *desc5 =
      "(Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/Class;Ljava/security/ProtectionDomain;[B)[B";
  static const char *desc6 =
      "(Ljava/lang/Module;Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/Class;Ljava/security/ProtectionDomain;[B)[B";

  for (int32_t ti = 0; ti < count; ti++) {
    int64_t tr = snap[ti].obj;
    jc_class *tk = jc_class_of(tr);
    if (tk == NULL) continue;
    jc_reflect_method_info info;
    memset(&info, 0, sizeof info);
    int32_t use6 = jc_reflect_lookup_method(tk, "transform", desc6, 1, 0, &info);
    if (!use6) {
      if (!jc_reflect_lookup_method(tk, "transform", desc5, 1, 0, &info)) continue;
    }
    if (info.fn == NULL) continue;

    jc_class *arrk = jc_class_for_name("[B");
    if (arrk == NULL) inst_throw("java/lang/IllegalStateException", "byte array class not loaded");
    jc_array *arr = (jc_array *)jc_newarray(arrk, cur_len, 1);
    if (cur_len > 0) memcpy(arr->data, cur, (size_t)cur_len);
    int64_t nameStr = inst_str(dotted);
    int64_t argv[8];
    int32_t n = 0;
    argv[n++] = tr;
    if (use6) {
      int64_t mod = jc_class_getModule((int64_t)(intptr_t)tk);
      argv[n++] = mod;
    }
    argv[n++] = loader;
    argv[n++] = nameStr;
    argv[n++] = class_being_redefined != NULL
                    ? (int64_t)(intptr_t)class_being_redefined
                    : 0;
    argv[n++] = 0; /* ProtectionDomain */
    argv[n++] = (int64_t)(intptr_t)arr;
    int64_t outv = 0;
    if (jc_call_with_loader_caught(info.declaring, info.fn, argv, n, &outv) != 0) {
      jc_throw(outv);
      return NULL;
    }
    int64_t res = outv;
    if (res == 0) continue;
    jc_class *rk = jc_class_of(res);
    if (rk == NULL || rk->name == NULL || strcmp(rk->name, "[B") != 0)
      inst_throw("java/lang/ClassFormatError", "transformer returned a non-byte array");
    jc_array *ra = (jc_array *)(intptr_t)res;
    int32_t new_len = ra->length;
    if (new_len <= 0) inst_throw("java/lang/ClassFormatError", "Empty class file");
    uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)new_len);
    memcpy(copy, ra->data, (size_t)new_len);
    owned = copy;
    cur = copy;
    cur_len = new_len;
  }
  if (owned != NULL) {
    if (out_len != NULL) *out_len = cur_len;
    return owned;
  }
#ifdef JC_DEBUG
  if (out_len != NULL) *out_len = base_len;
  return (uint8_t *)base;
#else
  if (out_len != NULL) *out_len = src_len;
  return (uint8_t *)src;
#endif
}

int64_t jc_instrument_transform_array(int64_t loader, int64_t requested_name,
                                      int64_t bytes, int32_t off, int32_t len,
                                      int32_t *out_len) {
  if (out_len != NULL) *out_len = len;
#ifdef JC_DEBUG
  if (!jc_instrument_has_transformers() && !jc_jvmti_has_class_hook()) return 0;
#else
  if (!jc_instrument_has_transformers()) return 0;
#endif
  if (bytes == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)bytes;
  if (off < 0 || len < 0 || (int64_t)off + (int64_t)len > (int64_t)a->length)
    jc_throw_aioobe();
  if (len <= 0) inst_throw("java/lang/ClassFormatError", "Empty class file");
  uint8_t *src = (uint8_t *)GC_MALLOC((size_t)len);
  memcpy(src, a->data + off, (size_t)len);
  char namebuf[512];
  const char *iname = NULL;
  if (peek_class_name(src, len, namebuf, sizeof namebuf)) iname = namebuf;
  else if (requested_name != 0) {
    char *req = inst_utf8(requested_name);
    if (req != NULL) {
      for (char *p = req; *p; p++) if (*p == '.') *p = '/';
      iname = req;
    }
  }
  int32_t tlen = len;
  uint8_t *out = jc_instrument_transform_raw(loader, iname, NULL, 0, src, len, &tlen);
  jc_class *arrk = jc_class_for_name("[B");
  if (arrk == NULL) return 0;
  jc_array *ra = (jc_array *)jc_newarray(arrk, tlen, 1);
  if (tlen > 0) memcpy(ra->data, out, (size_t)tlen);
  if (out_len != NULL) *out_len = tlen;
  return (int64_t)(intptr_t)ra;
}

int32_t jc_instrument_is_modifiable_class(int64_t self, int64_t cls) {
  (void)self;
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY || k->kind == JC_KIND_PRIMITIVE) return 0;
  if (jc_dynamic_is_hidden(k)) return 0;
  return jc_dynamic_is_class(k) || jc_aot_class_has_bytes(k);
}

void jc_instrument_retransform_classes(int64_t self, int64_t classes) {
  (void)self;
  if (classes == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)classes;
  for (int32_t i = 0; i < arr->length; i++) {
    int64_t cls = *(int64_t *)(arr->data + (size_t)i * 8);
    if (cls == 0) jc_throw_null();
    jc_class *k = (jc_class *)(intptr_t)cls;
    if ((!jc_dynamic_is_class(k) && !jc_aot_class_has_bytes(k)) ||
        jc_dynamic_is_hidden(k) || k->kind == JC_KIND_ARRAY || k->kind == JC_KIND_PRIMITIVE) {
      char msg[600];
      snprintf(msg, sizeof msg, "cannot retransform %s", k->name ? k->name : "?");
      inst_throw("java/lang/instrument/UnmodifiableClassException", msg);
      return;
    }
    const uint8_t *orig = NULL;
    int32_t orig_len = 0;
    if (!jc_dynamic_original_bytes(k, &orig, &orig_len)) {
      char msg[600];
      snprintf(msg, sizeof msg, "no original bytes for %s", k->name ? k->name : "?");
      inst_throw("java/lang/instrument/UnmodifiableClassException", msg);
      return;
    }
    int64_t loader = jc_class_get_classloader((int64_t)(intptr_t)k);
    int32_t out_len = orig_len;
    uint8_t *out = jc_instrument_transform_raw(loader, k->name, k, 1, orig, orig_len, &out_len);
    if (out != NULL && out != orig) {
      jc_dynamic_redefine_class_bytes(k, out, out_len);
#ifdef JC_DEBUG
      jc_jvmti_mark_class_redefined(k);
#endif
    } else if (out != NULL && out_len == orig_len) {
      /* Re-apply even when no transformer changed the bytes so a newly
       * retransform-capable transformer chain still sees the class. */
      jc_dynamic_redefine_class_bytes(k, out, out_len);
#ifdef JC_DEBUG
      jc_jvmti_mark_class_redefined(k);
#endif
    }
  }
}

void jc_instrument_redefine_classes(int64_t self, int64_t defs) {
  (void)self;
  if (defs == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)defs;
  for (int32_t i = 0; i < arr->length; i++) {
    int64_t def = *(int64_t *)(arr->data + (size_t)i * 8);
    if (def == 0) jc_throw_null();
    int64_t cls = *(int64_t *)((char *)(intptr_t)def + 8);
    int64_t bytes = *(int64_t *)((char *)(intptr_t)def + 16);
    if (cls == 0 || bytes == 0) jc_throw_null();
    jc_class *k = (jc_class *)(intptr_t)cls;
    if ((!jc_dynamic_is_class(k) && !jc_aot_class_has_bytes(k)) ||
        jc_dynamic_is_hidden(k) || k->kind == JC_KIND_ARRAY || k->kind == JC_KIND_PRIMITIVE) {
      char msg[600];
      snprintf(msg, sizeof msg, "cannot redefine %s", k->name ? k->name : "?");
      inst_throw("java/lang/instrument/UnmodifiableClassException", msg);
      return;
    }
    jc_array *ba = (jc_array *)(intptr_t)bytes;
    if (ba->length <= 0) inst_throw("java/lang/ClassFormatError", "Empty class file");
    uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)ba->length);
    memcpy(copy, ba->data, (size_t)ba->length);
    jc_dynamic_redefine_class_bytes(k, copy, ba->length);
#ifdef JC_DEBUG
    jc_jvmti_mark_class_redefined(k);
#endif
  }
}

static jc_class *class_at(int64_t o) { return (jc_class *)(intptr_t)o; }

static int64_t make_class_array(jc_class **items, int32_t n) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  if (arrk == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  for (int32_t i = 0; i < n; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = (int64_t)(intptr_t)items[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_instrument_get_all_loaded_classes(int64_t self) {
  (void)self;
  int32_t compiled_n = 0;
  jc_class **compiled = jc_runtime_class_list(&compiled_n);
  int32_t runtime_n = jc_classloader_collect_runtime_classes(NULL, 0);
  int32_t cap = compiled_n + runtime_n + 8;
  jc_class **all = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)cap);
  int32_t n = 0;
  for (int32_t i = 0; i < compiled_n && n < cap; i++) {
    jc_class *k = compiled[i];
    if (k == NULL) continue;
    int32_t dup = 0;
    for (int32_t j = 0; j < n; j++) if (all[j] == k) { dup = 1; break; }
    if (!dup) all[n++] = k;
  }
  if (runtime_n > 0 && n < cap) {
    jc_class **rest = all + n;
    int32_t got = jc_classloader_collect_runtime_classes(rest, cap - n);
    for (int32_t i = 0; i < got && n < cap; i++) {
      jc_class *k = rest[i];
      if (k == NULL) continue;
      int32_t dup = 0;
      for (int32_t j = 0; j < n; j++) if (all[j] == k) { dup = 1; break; }
      if (!dup) all[n++] = k;
    }
  }
  return make_class_array(all, n);
}

int64_t jc_instrument_get_initiated_classes(int64_t self, int64_t loader) {
  (void)self;
  int64_t allObj = jc_instrument_get_all_loaded_classes(0);
  if (allObj == 0) return 0;
  jc_array *all = (jc_array *)(intptr_t)allObj;
  jc_class **out = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(all->length + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < all->length; i++) {
    int64_t cls = *(int64_t *)(all->data + (size_t)i * 8);
    if (cls == 0) continue;
    if (jc_class_get_classloader(cls) == loader) out[n++] = class_at(cls);
  }
  return make_class_array(out, n);
}

int64_t jc_instrument_get_object_size(int64_t self, int64_t obj) {
  (void)self;
  if (obj == 0) jc_throw_null();
  if (jc_is_class_ptr(obj)) return (int64_t)sizeof(jc_class);
#ifndef JC_NO_GC
  return (int64_t)GC_size((void *)(intptr_t)obj);
#else
  jc_class *k = jc_class_of(obj);
  return k != NULL ? (int64_t)k->size : 16;
#endif
}

static void append_jar_search(int64_t loader, int64_t jarObj) {
  if (jarObj == 0) jc_throw_null();
  int64_t pathStr = jc_zipfile_getName(jarObj);
  char *path = inst_utf8(pathStr);
  if (path == NULL || path[0] == '\0')
    inst_throw("java/lang/IllegalArgumentException", "jar file has no path");
  jc_classloader_append_search_path(loader, path);
}

void jc_instrument_append_bootstrap_search(int64_t self, int64_t jarObj) {
  (void)self;
  append_jar_search(0, jarObj);
}

void jc_instrument_append_system_search(int64_t self, int64_t jarObj) {
  (void)self;
  append_jar_search(jc_classloader_system_loader(), jarObj);
}

void jc_instrument_set_native_prefix(int64_t self, int64_t transformer, int64_t prefix) {
  (void)self; (void)transformer; (void)prefix;
  inst_throw("java/lang/UnsupportedOperationException", "native method prefixes are not supported");
}

void jc_instrument_redefine_module(int64_t self, int64_t module, int64_t reads,
                                   int64_t exports, int64_t opens, int64_t uses,
                                   int64_t provides) {
  (void)self; (void)reads; (void)exports; (void)opens; (void)uses; (void)provides;
  if (module == 0) jc_throw_null();
}

int32_t jc_instrument_is_modifiable_module(int64_t self, int64_t module) {
  (void)self;
  if (module == 0) jc_throw_null();
  return 1;
}

/* java.lang.instrument.ClassDefinition */
void jc_instrument_cdef_init(int64_t self, int64_t cls, int64_t bytes) {
  if (self == 0) jc_throw_null();
  if (cls == 0 || bytes == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)self + 8) = cls;
  *(int64_t *)((char *)(intptr_t)self + 16) = bytes;
}

int64_t jc_instrument_cdef_class(int64_t self) {
  if (self == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)self + 8);
}

int64_t jc_instrument_cdef_bytes(int64_t self) {
  if (self == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)self + 16);
}
