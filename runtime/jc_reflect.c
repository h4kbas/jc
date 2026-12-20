/* Reflection subset: Class.forName, Method/Constructor.invoke, Field get/set. */
#include "jc.h"
#include "jc_big.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const jc_reflect_class *g_classes;
static int32_t g_count;

/* Per-loader reflection lookup cache.  Entries live in their class's method
   area: they cache the resolved metadata table pointers and declaring class,
   while every reflected Method/Field object still gets its own jc_member so
   setAccessible overrides remain object-local.  Unloading the defining loader
   releases the cache with the rest of jc_class_meta. */
typedef struct jc_rlookup_cache {
  struct jc_rlookup_cache *next;
  int32_t kind;   /* 0 method, 1 constructor, 2 field */
  int32_t supers;
  int32_t nargs;
  int32_t ctor;
  int32_t found;
  int32_t _pad;
  const char *name;
  const jc_reflect_class *rc;
  const jc_reflect_method *rm;
  const jc_reflect_field *rf;
  jc_class *decl;
} jc_rlookup_cache;

static pthread_mutex_t g_refcache_mu = PTHREAD_MUTEX_INITIALIZER;

static jc_rlookup_cache *reflect_cache_lookup(jc_class *cls, int32_t kind,
                                              int32_t supers, int32_t nargs,
                                              int32_t ctor, const char *name) {
  if (cls == NULL || name == NULL) return NULL;
  jc_class_meta *meta = cls->meta;
  if (meta == NULL) return NULL;
  pthread_mutex_lock(&g_refcache_mu);
  jc_rlookup_cache *found = NULL;
  for (jc_rlookup_cache *e = (jc_rlookup_cache *)meta->reflect_cache;
       e != NULL; e = e->next) {
    if (e->kind == kind && e->supers == supers && e->nargs == nargs &&
        e->ctor == ctor && strcmp(e->name, name) == 0) {
      found = e;
      break;
    }
  }
  pthread_mutex_unlock(&g_refcache_mu);
  return found;
}

static jc_rlookup_cache *reflect_cache_add(jc_class *cls, int32_t kind,
                                           int32_t supers, int32_t nargs,
                                           int32_t ctor, const char *name,
                                           const jc_reflect_class *rc,
                                           const jc_reflect_method *rm,
                                           const jc_reflect_field *rf,
                                           jc_class *decl, int32_t found) {
  if (cls == NULL || name == NULL) return NULL;
  jc_class_meta *meta = jc_class_meta_for(cls, 1);
  if (meta == NULL) return NULL;
  jc_rlookup_cache *e = (jc_rlookup_cache *)jc_method_area_alloc(
      meta, JC_MA_REFLECTION_CACHE, sizeof(jc_rlookup_cache));
  if (e == NULL) return NULL;
  e->kind = kind;
  e->supers = supers;
  e->nargs = nargs;
  e->ctor = ctor;
  e->found = found;
  e->name = name;
  e->rc = rc;
  e->rm = rm;
  e->rf = rf;
  e->decl = decl;
  pthread_mutex_lock(&g_refcache_mu);
  e->next = (jc_rlookup_cache *)meta->reflect_cache;
  meta->reflect_cache = e;
  pthread_mutex_unlock(&g_refcache_mu);
  return e;
}

void jc_register_reflection(const jc_reflect_class *classes, int32_t count) {
  g_classes = classes;
  g_count = count;
}

/* ensure_class runs the class initialiser like the JVM does on first active
 * use through reflection. The runtime state machine handles superclasses,
 * interfaces and recursive/concurrent requests. */
static void ensure_class(jc_class *k) {
  if (k != NULL) jc_ensure_class(k);
}

static const jc_reflect_class *find_class(jc_class *k) {
  jc_class *canon = jc_class_canonical(k);
  for (int32_t i = 0; i < g_count; i++) {
    if (g_classes[i].cls == canon) return &g_classes[i];
  }
  return jc_dynamic_reflect_meta(k != NULL ? k : canon);
}
#ifdef JC_DEBUG
const jc_reflect_class *jc_reflect_meta_for(jc_class *k) { return find_class(k); }
#endif

/* jc_reflect_call_close invokes a compiled close()V override on obj, walking
 * the class hierarchy like virtual dispatch. It returns 0 when the receiver
 * has no compiled close method so callers can use the runtime fallback. */
int32_t jc_reflect_call_close(int64_t obj) {
  if (obj == 0) return 0;
  jc_class *cls = jc_class_of(obj);
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc == NULL) continue;
    for (int32_t i = 0; i < rc->mcount; i++) {
      const jc_reflect_method *rm = &rc->methods[i];
      if (rm->ctor) continue;
      if (rm->access & 0x0002) continue; /* private */
      if (rm->access & 0x0008) continue; /* static */
      if (strcmp(rm->name, "close") != 0 || strcmp(rm->desc, "()V") != 0) continue;
      if (rm->fn == NULL) continue;
      ((void (*)(int64_t))rm->fn)(obj);
      return 1;
    }
  }
  return 0;
}

static void throw_reflective(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t str_new(const char *b) { return jc_string_from_utf8(b, (int32_t)strlen(b)); }

static char *to_utf8(int64_t s) {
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

static int64_t member_new(const char *cls, jc_member *m) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "reflection metadata is not compiled in");
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_member **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

static jc_member *member_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_member *m = *(jc_member **)((char *)(intptr_t)o + 8);
  if (m == NULL) jc_throw_null();
  return m;
}

static int64_t make_method(const jc_reflect_class *rc, const jc_reflect_method *rm,
                           jc_class *decl_cls) {
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  memset(m, 0, sizeof *m);
  m->accessible = 0;
  m->kind = rm->ctor ? 1 : 0;
  m->access = rm->access;
  m->pcount = rm->pcount;
  m->offset = 0;
  m->cls = decl_cls != NULL ? decl_cls : rc->cls;
  m->name = rm->name;
  m->desc = rm->desc;
  m->fn = rm->fn;
  m->addr = 0;
  m->param_names = rm->param_names;
  m->param_access = rm->param_access;
  m->param_count = rm->param_count;
  m->exceptions = rm->exceptions;
  m->exception_count = rm->exception_count;
  return member_new(rm->ctor ? "java/lang/reflect/Constructor" : "java/lang/reflect/Method", m);
}

static int64_t make_field(const jc_reflect_class *rc, const jc_reflect_field *rf,
                          jc_class *decl_cls) {
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  memset(m, 0, sizeof *m);
  m->accessible = 0;
  m->kind = 2;
  m->access = rf->access;
  m->pcount = 0;
  m->offset = rf->offset;
  m->cls = decl_cls != NULL ? decl_cls : rc->cls;
  m->name = rf->name;
  m->desc = rf->desc;
  m->fn = NULL;
  m->addr = rf->addr;
  return member_new("java/lang/reflect/Field", m);
}

static const char *nest_host_name(const jc_class *k) {
  if (k == NULL) return "";
  return k->nest_host != NULL && k->nest_host[0] != '\0' ? k->nest_host : k->name;
}

static int32_t same_package_name(const char *a, const char *b) {
  const char *sa = strrchr(a, '/');
  const char *sb = strrchr(b, '/');
  size_t la = sa == NULL ? 0 : (size_t)(sa - a);
  size_t lb = sb == NULL ? 0 : (size_t)(sb - b);
  if (la != lb) return 0;
  if (la == 0) return 1;
  return memcmp(a, b, la) == 0;
}

static int32_t class_in_host_nest(jc_class *host, jc_class *k) {
  if (host == k) return 1;
  if (host != NULL && k != NULL && host->name != NULL && k->nest_host != NULL &&
      k->nest_host[0] != '\0' && strcmp(host->name, k->nest_host) == 0)
    return 1;
  for (int32_t i = 0; i < host->nest_members_count; i++) {
    jc_class *m = (jc_class *)host->nest_members[i];
    if (m == k) return 1;
    if (m != NULL && k != NULL && strcmp(m->name, k->name) == 0) return 1;
  }
  return 0;
}

static int32_t class_same_nest(const jc_class *a, const jc_class *b) {
  if (a == NULL || b == NULL) return 0;
  if (a == b) return 1;
  const char *ha = nest_host_name(a);
  const char *hb = nest_host_name(b);
  if (strcmp(ha, hb) != 0) return 0;
  jc_class *host = jc_class_for_name(ha);
  if (host == NULL) return 0;
  return class_in_host_nest(host, (jc_class *)a) && class_in_host_nest(host, (jc_class *)b);
}

static int32_t class_is_subclass_of(const jc_class *sub, const jc_class *sup) {
  for (const jc_class *c = sub; c != NULL; c = c->super) {
    if (c == sup || strcmp(c->name, sup->name) == 0) return 1;
  }
  return 0;
}

/* class_accessible mirrors the JVM access check for classes, including
 * nestmates having private access to one another since Java 11. */
static int32_t class_accessible(jc_class *k, jc_class *caller) {
  if (k == NULL || caller == NULL || k == caller) return 1;
  if (k->kind == JC_KIND_ARRAY || k->kind == JC_KIND_PRIMITIVE) return 1;
  uint16_t flags = (uint16_t)k->access_flags;
  if (flags & 0x0002) return class_same_nest(k, caller);
  if (flags & 0x0001) return 1;
  if (same_package_name(k->name, caller->name)) return 1;
  if (class_same_nest(k, caller)) return 1;
  if ((flags & 0x0004) && class_is_subclass_of(caller, k)) return 1;
  return 0;
}

static int32_t member_accessible(jc_member *m, jc_class *caller, jc_class *receiver_cls) {
  if (m->accessible || caller == NULL) return 1;
  if (!class_accessible(m->cls, caller)) return 0;
  uint16_t flags = (uint16_t)m->access;
  if (flags & 0x0001) return 1; /* public */
  if (flags & 0x0002) {
    return m->cls == caller || class_same_nest(m->cls, caller);
  }
  int32_t same_pkg = same_package_name(m->cls->name, caller->name);
  if (flags & 0x0004) { /* protected */
    if (same_pkg) return 1;
    if (!class_is_subclass_of(caller, m->cls)) return 0;
    /* A protected instance member accessed from another package is only
     * accessible through a receiver that is the caller or a subtype of it. */
    if (receiver_cls != NULL && !class_is_subclass_of(receiver_cls, caller)) return 0;
    return 1;
  }
  return same_pkg;
}

static void check_member_access(jc_member *m, jc_class *caller, jc_class *receiver_cls) {
  if (member_accessible(m, caller, receiver_cls)) return;
  char msg[256];
  snprintf(msg, sizeof msg, "%s cannot access member %s of %s",
           caller != NULL ? caller->name : "<unknown>", m->name,
           m->cls != NULL ? m->cls->name : "<unknown>");
  throw_reflective("java/lang/IllegalAccessException", msg);
}

/* find_method searches the given class (and optionally supers) by name. */
static int64_t find_method_uncached(jc_class *cls, const char *name, int32_t nargs,
                                    int32_t ctor, int32_t supers,
                                    const jc_reflect_class **out_rc,
                                    const jc_reflect_method **out_rm,
                                    jc_class **out_decl) {
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->mcount; i++) {
        const jc_reflect_method *rm = &rc->methods[i];
        if (rm->ctor != ctor) continue;
        if (strcmp(rm->name, name) != 0) continue;
        if (nargs >= 0) {
          int32_t want = (rm->access & 0x0008) ? rm->pcount : rm->pcount - 1;
          if (want != nargs) continue;
        }
        if (out_rc != NULL) *out_rc = rc;
        if (out_rm != NULL) *out_rm = rm;
        if (out_decl != NULL) *out_decl = c;
        return 1;
      }
    }
    if (!supers) break;
  }
  return 0;
}

static int64_t find_method(jc_class *cls, const char *name, int32_t nargs, int32_t ctor,
                           int32_t supers) {
  if (cls == NULL) return 0;
  jc_rlookup_cache *hit = reflect_cache_lookup(cls, ctor ? 1 : 0, supers, nargs,
                                               ctor, name);
  if (hit != NULL) {
    if (!hit->found) return 0;
    return make_method(hit->rc, hit->rm, hit->decl);
  }
  const jc_reflect_class *rc = NULL;
  const jc_reflect_method *rm = NULL;
  jc_class *decl = NULL;
  int32_t found = find_method_uncached(cls, name, nargs, ctor, supers, &rc, &rm, &decl);
  reflect_cache_add(cls, ctor ? 1 : 0, supers, nargs, ctor, name, rc, rm, NULL, decl, found);
  if (!found) return 0;
  return make_method(rc, rm, decl);
}

int64_t jc_reflect_synthetic_method(int64_t cls, const char *name, const char *desc,
                                    void *fn, int32_t access, int32_t pcount) {
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  memset(m, 0, sizeof *m);
  m->kind = 0;
  m->access = access;
  m->pcount = pcount;
  m->cls = (jc_class *)(intptr_t)cls;
  m->name = name;
  m->desc = desc;
  m->fn = fn;
  return member_new("java/lang/reflect/Method", m);
}

int64_t jc_reflect_member_by_desc(int64_t cls, const char *name, const char *desc) {
  if (cls == 0 || name == NULL || desc == NULL) return 0;
  jc_class *c = (jc_class *)(intptr_t)cls;
  const jc_reflect_class *rc = find_class(c);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (strcmp(rm->name, name) != 0) continue;
    if (strcmp(rm->desc, desc) != 0) continue;
    return make_method(rc, rm, c);
  }
  return 0;
}

int32_t jc_reflect_member_jni_info(int64_t member, jc_class **cls, const char **name,
                                   const char **desc, int32_t *is_field, int32_t *access) {
  if (member == 0) return 0;
  jc_member *m = *(jc_member **)((char *)(intptr_t)member + 8);
  if (m == NULL || m->cls == NULL || m->name == NULL || m->desc == NULL) return 0;
  if (cls != NULL) *cls = m->cls;
  if (name != NULL) *name = m->name;
  if (desc != NULL) *desc = m->desc;
  if (is_field != NULL) *is_field = m->kind == 2 ? 1 : 0;
  if (access != NULL) *access = m->access;
  return 1;
}

int64_t jc_reflect_method_member(jc_class *cls, const char *name, const char *desc) {
  if (cls == NULL || name == NULL || desc == NULL) return 0;
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc == NULL) continue;
    for (int32_t i = 0; i < rc->mcount; i++) {
      const jc_reflect_method *rm = &rc->methods[i];
      if (strcmp(rm->name, name) != 0 || strcmp(rm->desc, desc) != 0) continue;
      return make_method(rc, rm, c);
    }
  }
  return 0;
}

int64_t jc_reflect_field_member(jc_class *cls, const char *name, const char *desc) {
  if (cls == NULL || name == NULL || desc == NULL) return 0;
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc == NULL) continue;
    for (int32_t i = 0; i < rc->fcount; i++) {
      const jc_reflect_field *rf = &rc->fields[i];
      if (strcmp(rf->name, name) != 0 || strcmp(rf->desc, desc) != 0) continue;
      return make_field(rc, rf, c);
    }
  }
  return 0;
}

static int64_t unsafe_make_field(jc_class *cls, const char *name) {
  if (cls == NULL || cls->name == NULL) return 0;
  const char *decl = NULL;
  const char *desc = NULL;
  if (strcmp(cls->name, "sun/misc/Unsafe") == 0) {
    if (strcmp(name, "theUnsafe") == 0) {
      decl = "sun/misc/Unsafe";
      desc = "Lsun/misc/Unsafe;";
    } else if (strcmp(name, "theInternalUnsafe") == 0) {
      decl = "jdk/internal/misc/Unsafe";
      desc = "Ljdk/internal/misc/Unsafe;";
    }
  } else if (strcmp(cls->name, "jdk/internal/misc/Unsafe") == 0) {
    if (strcmp(name, "theUnsafe") == 0) {
      decl = "jdk/internal/misc/Unsafe";
      desc = "Ljdk/internal/misc/Unsafe;";
    }
  }
  if (decl == NULL) return 0;
  jc_class *declcls = jc_class_for_name(decl);
  if (declcls == NULL) return 0;
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  memset(m, 0, sizeof *m);
  m->kind = 2;
  m->access = 0x001A; /* private static final */
  m->cls = cls;
  m->name = name;
  m->desc = desc;
  m->addr = jc_unsafe_theUnsafe_slot((int64_t)(intptr_t)declcls);
  return member_new("java/lang/reflect/Field", m);
}

static int64_t find_field(jc_class *cls, const char *name, int32_t supers) {
  int64_t uf = unsafe_make_field(cls, name);
  if (uf != 0) return uf;
  if (cls == NULL) return 0;
  jc_rlookup_cache *hit = reflect_cache_lookup(cls, 2, supers, 0, 0, name);
  if (hit != NULL) {
    if (!hit->found) return 0;
    return make_field(hit->rc, hit->rf, hit->decl);
  }
  const jc_reflect_class *rc = NULL;
  const jc_reflect_field *rf = NULL;
  jc_class *decl = NULL;
  int32_t found = 0;
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *crc = find_class(c);
    if (crc != NULL) {
      for (int32_t i = 0; i < crc->fcount; i++) {
        const jc_reflect_field *crf = &crc->fields[i];
        if (strcmp(crf->name, name) == 0) {
          rc = crc; rf = crf; decl = c; found = 1;
          break;
        }
      }
    }
    if (found || !supers) break;
  }
  reflect_cache_add(cls, 2, supers, 0, 0, name, rc, NULL, rf, decl, found);
  if (!found) return 0;
  return make_field(rc, rf, decl);
}

static int64_t reflect_forName_impl(int64_t name, int32_t initialize, int64_t loader,
                                    int32_t useLoader) {
  if (name == 0) jc_throw_null();
  jc_class *k = NULL;
  if (useLoader && loader != 0) {
    int64_t loaded = jc_classloader_v_loadClass(loader, name);
    if (loaded == 0) {
      char *src = to_utf8(name);
      throw_reflective("java/lang/ClassNotFoundException", src);
    }
    k = (jc_class *)(intptr_t)loaded;
  } else {
    char *src = to_utf8(name);
    size_t n = strlen(src);
    char *buf = (char *)GC_MALLOC(n + 1);
    for (size_t i = 0; i < n; i++) buf[i] = src[i] == '.' ? '/' : src[i];
    buf[n] = '\0';
    k = jc_class_for_name(buf);
    if (k == NULL) {
      int64_t loaded = jc_classloader_try_load(jc_classloader_system_loader(), name);
      if (loaded != 0) k = (jc_class *)(intptr_t)loaded;
    }
    if (k == NULL) {
      char msg[256];
      snprintf(msg, sizeof msg, "%s", src);
      throw_reflective("java/lang/ClassNotFoundException", msg);
    }
  }
  if (initialize) ensure_class(k);
  return (int64_t)(intptr_t)k;
}

int64_t jc_reflect_forName(int64_t name) {
  return reflect_forName_impl(name, 1, 0, 0);
}

int64_t jc_reflect_forName_init(int64_t name, int32_t initialize, int64_t loader) {
  return reflect_forName_impl(name, initialize, loader, loader != 0);
}

/* array_length returns the length of a Class[]/Object[] or 0 for null. */
static int32_t array_length(int64_t arr) {
  if (arr == 0) return 0;
  return ((jc_array *)(intptr_t)arr)->length;
}

static const char *prim_desc_name(char c) {
  switch (c) {
    case 'Z': return "boolean";
    case 'B': return "byte";
    case 'C': return "char";
    case 'S': return "short";
    case 'I': return "int";
    case 'J': return "long";
    case 'F': return "float";
    case 'D': return "double";
    case 'V': return "void";
  }
  return "";
}

static int32_t desc_matches_params(const char *desc, int64_t params) {
  const char *p = strchr(desc, '(');
  if (p == NULL) return 0;
  p++;
  int32_t argc = array_length(params);
  int64_t *slots = params != 0 ? (int64_t *)((jc_array *)(intptr_t)params)->data : NULL;
  int32_t i = 0;
  while (*p != ')' && *p != '\0') {
    if (i >= argc) return 0;
    const char *start = p;
    while (*p == '[') p++;
    if (*p == 'L') {
      while (*p != '\0' && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p != '\0') {
      p++;
    }
    char want[512];
    size_t n = (size_t)(p - start);
    if (n >= sizeof want) return 0;
    if (start[0] == 'L') {
      n -= 2;
      if (n >= sizeof want) return 0;
      memcpy(want, start + 1, n);
    } else {
      memcpy(want, start, n);
    }
    want[n] = 0;
    if (slots == NULL || slots[i] == 0) return 0;
    jc_class *kc = (jc_class *)(intptr_t)slots[i];
    const char *got = kc->name != NULL ? kc->name : "";
    const char *expect = want;
    char primbuf[16];
    if (want[0] != '[' && want[0] != 'L' && strlen(want) == 1) {
      snprintf(primbuf, sizeof primbuf, "%s", prim_desc_name(want[0]));
      expect = primbuf;
    }
    if (strcmp(got, expect) != 0) return 0;
    i++;
  }
  return i == argc;
}

static int64_t proxy_find_method(jc_class *k, const char *name, int64_t params) {
  int32_t n = jc_proxy_class_method_count(k);
  for (int32_t i = 0; i < n; i++) {
    const char *mn = NULL, *md = NULL;
    if (!jc_proxy_class_method_info(k, i, &mn, &md, NULL, NULL, NULL)) continue;
    if (strcmp(mn, name) != 0) continue;
    if (!desc_matches_params(md, params)) continue;
    return jc_proxy_class_method_object(k, i);
  }
  return 0;
}

int64_t jc_reflect_getDeclaredMethod(int64_t cls, int64_t name, int64_t params) {
  if (cls == 0 || name == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  int64_t m;
  if (jc_proxy_class_is_proxy_ptr(k)) {
    m = proxy_find_method(k, to_utf8(name), params);
  } else {
    m = find_method(k, to_utf8(name), array_length(params), 0, 0);
  }
  if (m == 0) throw_reflective("java/lang/NoSuchMethodException", to_utf8(name));
  return m;
}

int64_t jc_reflect_getMethod(int64_t cls, int64_t name, int64_t params) {
  if (cls == 0 || name == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  int64_t m;
  if (jc_proxy_class_is_proxy_ptr(k)) {
    m = proxy_find_method(k, to_utf8(name), params);
  } else {
    m = find_method(k, to_utf8(name), array_length(params), 0, 1);
  }
  if (m == 0) throw_reflective("java/lang/NoSuchMethodException", to_utf8(name));
  return m;
}

int64_t jc_reflect_getDeclaredConstructor(int64_t cls, int64_t params) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (jc_proxy_class_is_proxy_ptr(k)) {
    if (array_length(params) != 1)
      throw_reflective("java/lang/NoSuchMethodException", "<init>");
    return jc_proxy_class_constructor_object(k);
  }
  int64_t m = find_method(k, "<init>", array_length(params), 1, 0);
  if (m == 0) throw_reflective("java/lang/NoSuchMethodException", "<init>");
  return m;
}

static int64_t member_array(const char *arrCls, int64_t *items, int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name(arrCls), n, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) slots[i] = items[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_reflect_getDeclaredMethods(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *pk = (jc_class *)(intptr_t)cls;
  if (jc_proxy_class_is_proxy_ptr(pk)) {
    int32_t count = jc_proxy_class_method_count(pk);
    int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(count > 0 ? count : 1));
    int32_t n = 0;
    for (int32_t i = 0; i < count; i++) {
      int64_t m = jc_proxy_class_method_object(pk, i);
      if (m != 0) items[n++] = m;
    }
    return member_array("[Ljava/lang/reflect/Method;", items, n);
  }
  const jc_reflect_class *rc = find_class(pk);
  if (rc == NULL) return member_array("[Ljava/lang/reflect/Method;", NULL, 0);
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(rc->mcount > 0 ? rc->mcount : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    if (rc->methods[i].ctor) continue;
    items[n++] = make_method(rc, &rc->methods[i], (jc_class *)(intptr_t)cls);
  }
  return member_array("[Ljava/lang/reflect/Method;", items, n);
}

static int64_t constructors_array(int64_t cls, int32_t public_only) {
  if (cls == 0) jc_throw_null();
  jc_class *pk = (jc_class *)(intptr_t)cls;
  if (jc_proxy_class_is_proxy_ptr(pk)) {
    int64_t item = jc_proxy_class_constructor_object(pk);
    if (item == 0) return member_array("[Ljava/lang/reflect/Constructor;", NULL, 0);
    return member_array("[Ljava/lang/reflect/Constructor;", &item, 1);
  }
  const jc_reflect_class *rc = find_class(pk);
  if (rc == NULL) return member_array("[Ljava/lang/reflect/Constructor;", NULL, 0);
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(rc->mcount > 0 ? rc->mcount : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (!rm->ctor) continue;
    if (public_only && !(rm->access & 0x0001)) continue;
    items[n++] = make_method(rc, rm, (jc_class *)(intptr_t)cls);
  }
  return member_array("[Ljava/lang/reflect/Constructor;", items, n);
}

int64_t jc_reflect_getDeclaredConstructors(int64_t cls) {
  return constructors_array(cls, 0);
}

int64_t jc_reflect_getConstructors(int64_t cls) {
  return constructors_array(cls, 1);
}

int64_t jc_reflect_getDeclaredFields(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *uk = (jc_class *)(intptr_t)cls;
  if (uk->name != NULL && strcmp(uk->name, "sun/misc/Unsafe") == 0) {
    int64_t items[2];
    items[0] = unsafe_make_field(uk, "theUnsafe");
    items[1] = unsafe_make_field(uk, "theInternalUnsafe");
    return member_array("[Ljava/lang/reflect/Field;", items, 2);
  }
  if (uk->name != NULL && strcmp(uk->name, "jdk/internal/misc/Unsafe") == 0) {
    int64_t item = unsafe_make_field(uk, "theUnsafe");
    return member_array("[Ljava/lang/reflect/Field;", &item, 1);
  }
  const jc_reflect_class *rc = find_class(uk);
  if (rc == NULL) return member_array("[Ljava/lang/reflect/Field;", NULL, 0);
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(rc->fcount > 0 ? rc->fcount : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < rc->fcount; i++) items[n++] = make_field(rc, &rc->fields[i], uk);
  return member_array("[Ljava/lang/reflect/Field;", items, n);
}

/* ------------------------------------------------------- conversions */

static jc_class *box_class_for(char t) {
  switch (t) {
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

/* Primitive Class objects ("int", "long", ...) used by reflection. */
static jc_class *prim_class_for(char t) {
  switch (t) {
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

static jc_class *class_for_desc(const char *d) {
  if (d == NULL || *d == 0) return NULL;
  if (*d == 'L') {
    char buf[256];
    size_t n = 0;
    d++;
    while (*d != 0 && *d != ';' && n + 1 < sizeof buf) buf[n++] = *d++;
    buf[n] = 0;
    return jc_class_for_name(buf);
  }
  if (*d == '[') return jc_class_for_name(d);
  return prim_class_for(*d);
}

/* next_param_type yields the erased kind ('L' for any reference) and advances. */
static char next_param_type(const char **p) {
  const char *s = *p;
  while (*s == '[') {
    /* arrays are reference values at the ABI level */
    s++;
    while (*s == '[') s++;
    if (*s == 'L') {
      while (*s != '\0' && *s != ';') s++;
      if (*s == ';') s++;
    } else if (*s != '\0') {
      s++;
    }
    *p = s;
    return 'L';
  }
  char c = *s;
  if (c == '\0') {
    *p = s;
    return '\0';
  }
  if (c == 'L') {
    while (*s != '\0' && *s != ';') s++;
    if (*s == ';') s++;
    *p = s;
    return 'L';
  }
  *p = s + 1;
  return c;
}

static int64_t arg_to_raw(char kind, int64_t obj) {
  if (kind == 'L') return obj;
  if (obj == 0) jc_throw_null();
  return jc_unbox(obj);
}

static int64_t raw_to_boxed(char kind, int64_t raw) {
  if (kind == 'L') return raw;
  if (kind == 'V') return 0;
  jc_class *k = box_class_for(kind);
  if (k == NULL) return raw;
  return jc_box(k, raw);
}

typedef int64_t (*Fn8)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);

static int64_t call_member(jc_member *m, int64_t *argv, int32_t n) {
  if (m->fn == NULL) {
    throw_reflective("java/lang/UnsupportedOperationException", "method body is not compiled");
    return 0;
  }
  if (n > 8) {
    throw_reflective("java/lang/UnsupportedOperationException", "more than 8 reflective arguments");
    return 0;
  }
  int64_t exc = 0;
  if (jc_call_with_loader_caught(m->cls, m->fn, argv, n, &exc) != 0) {
    jc_class *eie = jc_class_for_name("java/lang/reflect/InvocationTargetException");
    if (eie == NULL) {
      jc_throw(exc);
      return 0;
    }
    jc_object *t = (jc_object *)jc_alloc(eie);
    jc_throwable_init_cause_only((int64_t)(intptr_t)t, exc);
    jc_throw((int64_t)(intptr_t)t);
    return 0;
  }
  return exc;
}

/* jc_reflect_has_noarg_ctor reports whether a compiled class has a
 * no-argument constructor in the reflection table. */
int32_t jc_reflect_has_noarg_ctor(int64_t cls) {
  if (cls == 0) return 0;
  int64_t m = find_method((jc_class *)(intptr_t)cls, "<init>", 0, 1, 0);
  return m != 0;
}

/* jc_reflect_try_invoke calls a virtual method by name if the compiled class
 * (or a superclass) provides it. Arguments are raw ABI values at this level
 * (reference arguments and primitive bits both pass as i64). */
int32_t jc_reflect_try_invoke(int64_t obj, const char *name, int32_t argc,
                              int64_t *args, int64_t *out) {
  if (obj == 0 || name == NULL) return 0;
  int64_t m = find_method(jc_class_of(obj), name, argc, 0, 1);
  if (m == 0) return 0;
  jc_member *mm = member_of(m);
  if (mm->fn == NULL) return 0;
  if (argc + 1 > 8) return 0;
  int64_t a[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  a[0] = obj;
  for (int32_t i = 0; i < argc; i++) a[i + 1] = args[i];
  int64_t (*fn)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t) =
      (int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t))mm->fn;
  int64_t raw = fn(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
  if (out != NULL) *out = raw;
  return 1;
}

/* build_args converts the Object[] arguments for a member call. */
static int32_t build_args(jc_member *m, int64_t args, int64_t receiver, int64_t *argv) {
  int32_t n = 0;
  if (!(m->access & 0x0008) && m->kind != 2) argv[n++] = receiver;
  const char *desc = m->desc;
  const char *p = strchr(desc, '(');
  if (p == NULL) return n;
  p++;
  int32_t argc = array_length(args);
  int64_t *slots = args == 0 ? NULL : (int64_t *)((jc_array *)(intptr_t)args)->data;
  int32_t i = 0;
  while (*p != ')' && *p != '\0') {
    char kind = next_param_type(&p);
    int64_t v = (i < argc && slots != NULL) ? slots[i] : 0;
    argv[n++] = arg_to_raw(kind, v);
    i++;
  }
  return n;
}

static char return_kind(jc_member *m) {
  const char *p = strchr(m->desc, ')');
  if (p == NULL) return 'V';
  p++;
  if (*p == '[') return 'L';
  if (*p == 'L') return 'L';
  return *p;
}

int64_t jc_reflect_method_invoke_caller(int64_t method, int64_t receiver, int64_t args,
                                             jc_class *caller) {
  jc_member *m = member_of(method);
  if (m->kind != 0) throw_reflective("java/lang/IllegalArgumentException", "not a method");
  jc_class *receiver_cls = NULL;
  if (!(m->access & 0x0008) && receiver != 0) receiver_cls = jc_class_of(receiver);
  check_member_access(m, caller, receiver_cls);
  if (m->access & 0x0008) ensure_class(m->cls);
  int64_t argv[8];
  int32_t n = build_args(m, args, receiver, argv);
  void *fn = m->fn;
  jc_member resolved_copy;
  int32_t resolved = 0;
  if (receiver != 0 && (m->access & 0x0008) == 0) {
    jc_class *rc = jc_class_of(receiver);
    if (jc_proxy_class_is_proxy_ptr(rc)) {
      if (fn == NULL) {
        void *pfn = jc_proxy_impl_fn(m->name, m->desc);
        if (pfn != NULL) {
          fn = pfn;
          resolved = 1;
        }
      }
    } else if ((m->access & 0x0002) == 0) {
      /* Method.invoke performs virtual dispatch for non-private instance
         methods, including interface methods declared without a body. */
      void *vfn = NULL;
      if (m->cls != NULL && (m->cls->access_flags & 0x0200) != 0)
        vfn = jc_itab_lookup_opt(rc, m->cls, m->name, m->desc);
      if (vfn == NULL) {
        jc_reflect_method_info ri;
        if (jc_reflect_lookup_method(rc, m->name, m->desc, 1, 0, &ri))
          vfn = ri.fn;
      }
      if (vfn != NULL) {
        fn = vfn;
        resolved = 1;
      }
    }
  }
  if (resolved) {
    resolved_copy = *m;
    resolved_copy.fn = fn;
    m = &resolved_copy;
  }
  int64_t raw = call_member(m, argv, n);
  return raw_to_boxed(return_kind(m), raw);
}

int64_t jc_reflect_method_invoke(int64_t method, int64_t receiver, int64_t args) {
  return jc_reflect_method_invoke_caller(method, receiver, args, NULL);
}

int64_t jc_reflect_constructor_newInstance_caller(int64_t ctor, int64_t args, jc_class *caller) {
  jc_member *m = member_of(ctor);
  if (m->kind != 1) throw_reflective("java/lang/IllegalArgumentException", "not a constructor");
  check_member_access(m, caller, m->cls);
  ensure_class(m->cls);
  jc_object *obj = (jc_object *)jc_alloc(m->cls);
  int64_t argv[8];
  int32_t n = 0;
  argv[n++] = (int64_t)(intptr_t)obj;
  const char *p = strchr(m->desc, '(');
  if (p != NULL) p++;
  int32_t argc = array_length(args);
  int64_t *slots = args == 0 ? NULL : (int64_t *)((jc_array *)(intptr_t)args)->data;
  int32_t i = 0;
  while (p != NULL && *p != ')' && *p != '\0') {
    char kind = next_param_type(&p);
    int64_t v = (i < argc && slots != NULL) ? slots[i] : 0;
    argv[n++] = arg_to_raw(kind, v);
    i++;
  }
  call_member(m, argv, n);
  return (int64_t)(intptr_t)obj;
}

void *jc_reflect_method_fn(jc_class *cls, const char *name, const char *desc) {
  if (cls == NULL || name == NULL || desc == NULL) return NULL;
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc == NULL) continue;
    for (int32_t i = 0; i < rc->mcount; i++) {
      const jc_reflect_method *rm = &rc->methods[i];
      if (rm->ctor) continue;
      if (strcmp(rm->name, name) == 0 && strcmp(rm->desc, desc) == 0) return rm->fn;
    }
  }
  return NULL;
}

int64_t jc_reflect_constructor_newInstance(int64_t ctor, int64_t args) {
  return jc_reflect_constructor_newInstance_caller(ctor, args, NULL);
}

int64_t jc_reflect_class_newInstance_caller(int64_t cls, jc_class *caller) {
  if (cls == 0) jc_throw_null();
  int64_t ctor = find_method((jc_class *)(intptr_t)cls, "<init>", 0, 1, 0);
  if (ctor == 0) throw_reflective("java/lang/InstantiationException", "no no-arg constructor");
  return jc_reflect_constructor_newInstance_caller(ctor, 0, caller);
}

int64_t jc_reflect_class_newInstance(int64_t cls) {
  return jc_reflect_class_newInstance_caller(cls, NULL);
}

int64_t jc_reflect_field_get_caller(int64_t field, int64_t receiver, jc_class *caller) {
  jc_member *m = member_of(field);
  if (m->kind != 2) throw_reflective("java/lang/IllegalArgumentException", "not a field");
  jc_class *receiver_cls = NULL;
  if (!(m->access & 0x0008) && receiver != 0) receiver_cls = jc_class_of(receiver);
  check_member_access(m, caller, receiver_cls);
  const char *d = m->desc;
  int is_ref = d[0] == '[' || d[0] == 'L';
  int64_t raw;
  if (m->access & 0x0008) {
    ensure_class(m->cls);
    if (m->access & 0x0040)
      raw = is_ref ? jc_static_get_in_ref_ordered(m->cls, (void *)(intptr_t)m->addr)
                   : jc_static_get_in_ordered(m->cls, (void *)(intptr_t)m->addr);
    else
      raw = is_ref ? jc_static_get_in_ref(m->cls, (void *)(intptr_t)m->addr)
                   : jc_static_get_in(m->cls, (void *)(intptr_t)m->addr);
  } else {
    if (receiver == 0) jc_throw_null();
    int64_t *slot = (int64_t *)((char *)(intptr_t)receiver + m->offset);
    if (m->access & 0x0040) raw = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
    else if (m->access & 0x0010) raw = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    else raw = *slot;
  }
  if (is_ref) return raw;
  return raw_to_boxed(d[0], raw);
}

int64_t jc_reflect_field_get(int64_t field, int64_t receiver) {
  return jc_reflect_field_get_caller(field, receiver, NULL);
}

void jc_reflect_field_set_caller(int64_t field, int64_t receiver, int64_t value,
                                 jc_class *caller) {
  jc_member *m = member_of(field);
  if (m->kind != 2) throw_reflective("java/lang/IllegalArgumentException", "not a field");
  jc_class *receiver_cls = NULL;
  if (!(m->access & 0x0008) && receiver != 0) receiver_cls = jc_class_of(receiver);
  check_member_access(m, caller, receiver_cls);
  const char *d = m->desc;
  int is_ref = d[0] == '[' || d[0] == 'L';
  char kind = is_ref ? 'L' : d[0];
  int64_t raw = arg_to_raw(kind, value);
  if (m->access & 0x0008) {
    ensure_class(m->cls);
    if (m->access & 0x0040) {
      if (is_ref) jc_static_put_in_ref_ordered(m->cls, (void *)(intptr_t)m->addr, raw);
      else jc_static_put_in_ordered(m->cls, (void *)(intptr_t)m->addr, raw);
    } else {
      if (is_ref) jc_static_put_in_ref(m->cls, (void *)(intptr_t)m->addr, raw);
      else jc_static_put_in(m->cls, (void *)(intptr_t)m->addr, raw);
    }
  } else {
    if (receiver == 0) jc_throw_null();
    int64_t *slot = (int64_t *)((char *)(intptr_t)receiver + m->offset);
    if (m->access & 0x0040) __atomic_store_n(slot, raw, __ATOMIC_SEQ_CST);
    else if (m->access & 0x0010) __atomic_store_n(slot, raw, __ATOMIC_RELEASE);
    else *slot = raw;
  }
}

void jc_reflect_field_set(int64_t field, int64_t receiver, int64_t value) {
  jc_reflect_field_set_caller(field, receiver, value, NULL);
}

static int64_t str_new_c(const char *b) { return jc_string_from_utf8(b, (int32_t)strlen(b)); }

static int64_t class_simple_name(jc_class *k) {
  if (k == NULL) return str_new_c("");
  const char *hd = jc_dynamic_hidden_display_name(k);
  if (hd != NULL) {
    const char *dot = strrchr(hd, '.');
    return str_new_c(dot != NULL ? dot + 1 : hd);
  }
  if (k->kind == JC_KIND_ARRAY) {
    if (k->component == NULL) return str_new_c("[]");
    int64_t base = class_simple_name(k->component);
    jc_string *b = (jc_string *)(intptr_t)base;
    char *buf = (char *)GC_MALLOC((size_t)b->length * 3 + 3);
    size_t n = 0;
    for (int32_t i = 0; i < b->length; i++) {
      uint32_t c = b->chars[i];
      if (c < 0x80) buf[n++] = (char)c;
      else if (c < 0x800) { buf[n++] = (char)(0xC0 | (c >> 6)); buf[n++] = (char)(0x80 | (c & 0x3F)); }
      else { buf[n++] = (char)(0xE0 | (c >> 12)); buf[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); buf[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    buf[n++] = '['; buf[n++] = ']'; buf[n] = '\0';
    return jc_string_from_utf8(buf, (int32_t)n);
  }
  if (k->kind == JC_KIND_PRIMITIVE) return str_new_c(k->name);
  if (k->has_inner) {
    return str_new_c(k->inner_name != NULL ? k->inner_name : "");
  }
  const char *name = k->name;
  const char *base = strrchr(name, '/');
  base = base == NULL ? name : base + 1;
  if (base[0] != '$') {
    const char *dollar = strrchr(base, '$');
    if (dollar != NULL) base = dollar + 1;
  }
  return str_new_c(base);
}

int64_t jc_class_getSimpleName(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return class_simple_name((jc_class *)(intptr_t)cls);
}

static int32_t class_modifier_flags(jc_class *k) {
  if (k == NULL) return 0;
  if (k->kind == JC_KIND_ARRAY) {
    int32_t visibility = k->component != NULL ? (class_modifier_flags(k->component) & 0x0007) : 0x0001;
    return visibility | 0x0410; /* final | abstract */
  }
  if (k->kind == JC_KIND_PRIMITIVE || jc_class_isPrimitive((int64_t)(intptr_t)k)) return 0x411;
  return (int32_t)(k->access_flags & 0x7E1F);
}

int32_t jc_class_getModifiers(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return class_modifier_flags((jc_class *)(intptr_t)cls);
}

int32_t jc_class_isSynthetic(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return (k->access_flags & 0x1000) != 0;
}

int32_t jc_class_isInterface(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return (k->access_flags & 0x0200) != 0;
}

/* Built-in runtime enum catalogue. These classes have hand-written
 * representations rather than class files, so their constants are materialised
 * through the corresponding runtime constructors. */
typedef struct jc_builtin_enum_def {
  const char *cls;
  int32_t count;
  const char *const *names;
  int32_t mode;
  int32_t base;
} jc_builtin_enum_def;

enum {
  JC_BE_ANNO0 = 1,
  JC_BE_ANNO1,
  JC_BE_MONTH,
  JC_BE_DOW,
  JC_BE_ROUNDING,
  JC_BE_NORMALIZER,
  JC_BE_CHRONOFIELD,
  JC_BE_CHRONOUNIT,
  JC_BE_FS,
  JC_BE_TIMEUNIT,
  JC_BE_LOCALE_CATEGORY,
  JC_BE_SER_STATUS,
  JC_BE_LOOKUP_CLASS_OPTION,
};

static const char *const jc_be_retention_names[] = {"SOURCE", "CLASS", "RUNTIME"};
static const char *const jc_be_element_names[] = {
  "TYPE", "FIELD", "METHOD", "PARAMETER", "CONSTRUCTOR", "LOCAL_VARIABLE",
  "ANNOTATION_TYPE", "PACKAGE", "TYPE_PARAMETER", "TYPE_USE", "MODULE", "RECORD_COMPONENT"
};
static const char *const jc_be_month_names[] = {
  "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
  "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
};
static const char *const jc_be_dow_names[] = {
  "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"
};
static const char *const jc_be_rounding_names[] = {
  "UP", "DOWN", "CEILING", "FLOOR", "HALF_UP", "HALF_DOWN", "HALF_EVEN", "UNNECESSARY"
};
static const char *const jc_be_normalizer_names[] = {"NFD", "NFC", "NFKD", "NFKC"};
static const char *const jc_be_chronofield_names[] = {
  "NANO_OF_SECOND", "NANO_OF_DAY", "MICRO_OF_SECOND", "MICRO_OF_DAY",
  "MILLI_OF_SECOND", "MILLI_OF_DAY", "SECOND_OF_MINUTE", "SECOND_OF_DAY",
  "MINUTE_OF_HOUR", "MINUTE_OF_DAY", "HOUR_OF_AMPM", "CLOCK_HOUR_OF_AMPM",
  "HOUR_OF_DAY", "CLOCK_HOUR_OF_DAY", "AMPM_OF_DAY", "DAY_OF_WEEK",
  "ALIGNED_DAY_OF_WEEK_IN_MONTH", "ALIGNED_DAY_OF_WEEK_IN_YEAR", "DAY_OF_MONTH",
  "DAY_OF_YEAR", "EPOCH_DAY", "ALIGNED_WEEK_OF_MONTH", "ALIGNED_WEEK_OF_YEAR",
  "MONTH_OF_YEAR", "PROLEPTIC_MONTH", "YEAR_OF_ERA", "YEAR", "ERA",
  "INSTANT_SECONDS", "OFFSET_SECONDS"
};
static const char *const jc_be_chronounit_names[] = {
  "NANOS", "MICROS", "MILLIS", "SECONDS", "MINUTES", "HOURS", "HALF_DAYS",
  "DAYS", "WEEKS", "MONTHS", "YEARS", "DECADES", "CENTURIES", "MILLENNIA",
  "ERAS", "FOREVER"
};
static const char *const jc_be_linkoption_names[] = {"NOFOLLOW_LINKS"};
static const char *const jc_be_copyoption_names[] = {"REPLACE_EXISTING", "COPY_ATTRIBUTES", "ATOMIC_MOVE"};
static const char *const jc_be_openoption_names[] = {
  "READ", "WRITE", "APPEND", "TRUNCATE_EXISTING", "CREATE", "CREATE_NEW",
  "DELETE_ON_CLOSE", "SPARSE", "SYNC", "DSYNC"
};
static const char *const jc_be_visitoption_names[] = {"FOLLOW_LINKS"};
static const char *const jc_be_posixperm_names[] = {
  "OWNER_READ", "OWNER_WRITE", "OWNER_EXECUTE", "GROUP_READ", "GROUP_WRITE",
  "GROUP_EXECUTE", "OTHERS_READ", "OTHERS_WRITE", "OTHERS_EXECUTE"
};
static const char *const jc_be_accessmode_names[] = {"READ", "WRITE", "EXECUTE"};
static const char *const jc_be_timeunit_names[] = {
  "NANOSECONDS", "MICROSECONDS", "MILLISECONDS", "SECONDS", "MINUTES", "HOURS", "DAYS"
};
static const char *const jc_be_locale_category_names[] = {"DISPLAY", "FORMAT"};
static const char *const jc_be_ser_status_names[] = {"UNDECIDED", "ALLOWED", "REJECTED"};
static const char *const jc_be_lookup_class_option_names[] = {"NESTMATE", "STRONG"};

static const jc_builtin_enum_def jc_builtin_enums[] = {
  {"java/lang/annotation/RetentionPolicy", 3, jc_be_retention_names, JC_BE_ANNO0, 0},
  {"java/lang/annotation/ElementType", 12, jc_be_element_names, JC_BE_ANNO1, 0},
  {"java/time/Month", 12, jc_be_month_names, JC_BE_MONTH, 0},
  {"java/time/DayOfWeek", 7, jc_be_dow_names, JC_BE_DOW, 0},
  {"java/math/RoundingMode", 8, jc_be_rounding_names, JC_BE_ROUNDING, 0},
  {"java/text/Normalizer$Form", 4, jc_be_normalizer_names, JC_BE_NORMALIZER, 0},
  {"java/time/temporal/ChronoField", 30, jc_be_chronofield_names, JC_BE_CHRONOFIELD, 0},
  {"java/time/temporal/ChronoUnit", 16, jc_be_chronounit_names, JC_BE_CHRONOUNIT, 0},
  {"java/nio/file/LinkOption", 1, jc_be_linkoption_names, JC_BE_FS, 0},
  {"java/nio/file/StandardCopyOption", 3, jc_be_copyoption_names, JC_BE_FS, 1},
  {"java/nio/file/StandardOpenOption", 10, jc_be_openoption_names, JC_BE_FS, 4},
  {"java/nio/file/FileVisitOption", 1, jc_be_visitoption_names, JC_BE_FS, 14},
  {"java/nio/file/attribute/PosixFilePermission", 9, jc_be_posixperm_names, JC_BE_FS, 19},
  {"java/nio/file/AccessMode", 3, jc_be_accessmode_names, JC_BE_FS, 28},
  {"java/util/concurrent/TimeUnit", 7, jc_be_timeunit_names, JC_BE_TIMEUNIT, 0},
  {"java/util/Locale$Category", 2, jc_be_locale_category_names, JC_BE_LOCALE_CATEGORY, 0},
  {"java/io/ObjectInputFilter$Status", 3, jc_be_ser_status_names, JC_BE_SER_STATUS, 0},
  {"java/lang/invoke/MethodHandles$Lookup$ClassOption", 2, jc_be_lookup_class_option_names, JC_BE_LOOKUP_CLASS_OPTION, 0},
};

static const jc_builtin_enum_def *jc_builtin_enum_lookup(const char *name) {
  if (name == NULL) return NULL;
  for (size_t i = 0; i < sizeof jc_builtin_enums / sizeof jc_builtin_enums[0]; i++) {
    if (strcmp(jc_builtin_enums[i].cls, name) == 0) return &jc_builtin_enums[i];
  }
  return NULL;
}

int32_t jc_builtin_enum_count(const char *name) {
  const jc_builtin_enum_def *d = jc_builtin_enum_lookup(name);
  return d == NULL ? 0 : d->count;
}

const char *jc_builtin_enum_name(const char *name, int32_t index) {
  const jc_builtin_enum_def *d = jc_builtin_enum_lookup(name);
  if (d == NULL || index < 0 || index >= d->count) return NULL;
  return d->names[index];
}

int64_t jc_builtin_enum_constant(const char *name, int32_t index) {
  const jc_builtin_enum_def *d = jc_builtin_enum_lookup(name);
  if (d == NULL || index < 0 || index >= d->count) return 0;
  switch (d->mode) {
    case JC_BE_ANNO0: return jc_anno_enum_of(0, index);
    case JC_BE_ANNO1: return jc_anno_enum_of(1, index);
    case JC_BE_MONTH: return jc_month_of(index);
    case JC_BE_DOW: return jc_dow_of(index);
    case JC_BE_ROUNDING: return jc_roundingmode_of(index);
    case JC_BE_NORMALIZER: return jc_normalizer_form(index);
    case JC_BE_CHRONOFIELD: return jc_chronofield_of(index);
    case JC_BE_CHRONOUNIT: return jc_chronounit_of(index);
    case JC_BE_FS: return jc_fs_enum(d->base + index);
    case JC_BE_TIMEUNIT: return jc_timeunit_of(index);
    case JC_BE_LOCALE_CATEGORY: return jc_locale_category(index);
    case JC_BE_SER_STATUS: return jc_ser_filter_status(index);
    case JC_BE_LOOKUP_CLASS_OPTION: return jc_lookup_class_option(index);
  }
  return 0;
}

int32_t jc_class_isEnum(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (jc_builtin_enum_count(k->name) > 0) return 1;
  if ((k->access_flags & 0x4000) != 0)
    return k->super != NULL && strcmp(k->super->name, "java/lang/Enum") == 0;
  return 0;
}

int64_t jc_class_getEnumConstants(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!jc_class_isEnum(cls)) return 0;
  int32_t count = 0;
  int32_t builtin = 0;
  if (jc_builtin_enum_count(k->name) > 0) {
    builtin = 1;
    count = jc_builtin_enum_count(k->name);
  } else {
    ensure_class(k);
    count = jc_reflect_enum_constants(k, NULL, 0);
  }
  char arrName[512];
  snprintf(arrName, sizeof arrName, "[L%s;", k->name);
  jc_class *arrk = jc_class_for_name(arrName);
  if (arrk == NULL) arrk = jc_intern_array_class(arrName);
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  if (builtin) {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < count; i++)
      slots[i] = jc_builtin_enum_constant(k->name, i);
  } else if (count > 0) {
    jc_reflect_enum_constants(k, (int64_t *)a->data, count);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_class_getSigners(int64_t cls) {
  return jc_class_signers(cls);
}

int32_t jc_class_isAnnotation(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return (k->access_flags & 0x2000) != 0;
}

int32_t jc_class_isAnonymousClass(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return k->has_inner && k->inner_name != NULL && k->inner_name[0] == '\0';
}

int32_t jc_class_isMemberClass(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return k->has_inner && k->outer_class != NULL && k->outer_class[0] != '\0';
}

int32_t jc_class_isLocalClass(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return k->has_enclosing_method && !jc_class_isAnonymousClass(cls);
}

int64_t jc_class_getEnclosingClass(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->enclosing_class == NULL || k->enclosing_class[0] == '\0') return 0;
  jc_class *ec = jc_class_for_name(k->enclosing_class);
  return ec == NULL ? 0 : (int64_t)(intptr_t)ec;
}

static int64_t class_array(const jc_class *const *items, int32_t count) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  for (int32_t i = 0; i < count; i++) {
    *(int64_t *)(a->data + (size_t)i * 8) =
        items[i] == NULL ? 0 : (int64_t)(intptr_t)items[i];
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_class_getDeclaredClasses(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  return class_array(k->declared_classes, k->declared_classes_count);
}

int64_t jc_class_getInterfaces(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_PRIMITIVE) return class_array(NULL, 0);
  if (k->kind == JC_KIND_ARRAY) {
    const jc_class *items[2];
    items[0] = jc_class_for_name("java/lang/Cloneable");
    items[1] = jc_class_for_name("java/io/Serializable");
    return class_array(items, 2);
  }
  return class_array(k->interfaces, k->interfaces_count);
}

int64_t jc_class_getClasses(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  int32_t total = 0;
  for (jc_class *c = k; c != NULL; c = c->super) {
    for (int32_t i = 0; i < c->declared_classes_count; i++) {
      jc_class *m = (jc_class *)c->declared_classes[i];
      if (m != NULL && (m->access_flags & 0x0001)) total++;
    }
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, total, 8);
  int32_t n = 0;
  for (jc_class *c = k; c != NULL; c = c->super) {
    for (int32_t i = 0; i < c->declared_classes_count; i++) {
      jc_class *m = (jc_class *)c->declared_classes[i];
      if (m == NULL || !(m->access_flags & 0x0001)) continue;
      int32_t dup = 0;
      for (int32_t j = 0; j < n; j++) {
        if (*(int64_t *)(a->data + (size_t)j * 8) == (int64_t)(intptr_t)m) { dup = 1; break; }
      }
      if (!dup) *(int64_t *)(a->data + (size_t)n++ * 8) = (int64_t)(intptr_t)m;
    }
  }
  if (n != total) {
    jc_array *b = (jc_array *)jc_newarray(arrk, n, 8);
    memcpy(b->data, a->data, (size_t)n * 8);
    a = b;
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_class_getDeclaringClass(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->outer_class == NULL || k->outer_class[0] == '\0') return 0;
  jc_class *outer = jc_class_for_name(k->outer_class);
  return outer == NULL ? 0 : (int64_t)(intptr_t)outer;
}

int64_t jc_class_getNestHost(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->nest_host == NULL || k->nest_host[0] == '\0') return cls;
  jc_class *host = jc_class_for_name(k->nest_host);
  return host == NULL ? cls : (int64_t)(intptr_t)host;
}

int64_t jc_class_getNestMembers(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  jc_class *host = k;
  if (k->nest_host != NULL && k->nest_host[0] != '\0') {
    jc_class *h = jc_class_for_name(k->nest_host);
    if (h != NULL) host = h;
  }
  int32_t count = 1 + (host->nest_members_count > 0 ? host->nest_members_count : 0);
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  int32_t n = 0;
  *(int64_t *)(a->data + (size_t)n++ * 8) = (int64_t)(intptr_t)host;
  for (int32_t i = 0; i < host->nest_members_count; i++) {
    jc_class *m = (jc_class *)host->nest_members[i];
    if (m == NULL || m == host) continue;
    *(int64_t *)(a->data + (size_t)n++ * 8) = (int64_t)(intptr_t)m;
  }
  if (n != count) {
    /* Keep array length exact if duplicate/skipped entries occurred. */
    jc_array *b = (jc_array *)jc_newarray(arrk, n, 8);
    memcpy(b->data, a->data, (size_t)n * 8);
    a = b;
  }
  return (int64_t)(intptr_t)a;
}

int32_t jc_class_isNestmateOf(int64_t cls, int64_t other) {
  if (cls == 0 || other == 0) jc_throw_null();
  return class_same_nest((jc_class *)(intptr_t)cls, (jc_class *)(intptr_t)other);
}

static int64_t enclosing_member(int64_t cls, int32_t ctor) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!k->has_enclosing_method || k->enclosing_class == NULL || k->enclosing_method == NULL) return 0;
  int32_t is_ctor = strcmp(k->enclosing_method, "<init>") == 0;
  if (ctor != is_ctor) return 0;
  jc_class *ec = jc_class_for_name(k->enclosing_class);
  if (ec == NULL) return 0;
  const jc_reflect_class *rc = find_class(ec);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (strcmp(rm->name, k->enclosing_method) != 0) continue;
    if (k->enclosing_desc != NULL && strcmp(rm->desc, k->enclosing_desc) != 0) continue;
    return make_method(rc, rm, ec);
  }
  return 0;
}

int64_t jc_reflect_getEnclosingMethod(int64_t cls) {
  return enclosing_member(cls, 0);
}

int64_t jc_reflect_getEnclosingConstructor(int64_t cls) {
  return enclosing_member(cls, 1);
}
int64_t jc_member_class(int64_t member) {
  return (int64_t)(intptr_t)member_of(member)->cls;
}

int32_t jc_member_kind(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind == 2) return 2; /* field */
  return 1;                   /* method or constructor */
}

const char *jc_member_name_c(int64_t member) { return member_of(member)->name; }

const char *jc_member_desc_c(int64_t member) { return member_of(member)->desc; }

int64_t jc_reflect_member_name(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind == 1) {
    if (m->cls == NULL) return str_new_c("");
    return jc_class_getName(m->cls);
  }
  return str_new(m->name);
}
int32_t jc_reflect_member_modifiers(int64_t member) { return member_of(member)->access; }

int32_t jc_reflect_field_offset(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind != 2) throw_reflective("java/lang/IllegalArgumentException", "not a field");
  return m->offset;
}

int64_t jc_reflect_field_addr(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind != 2) throw_reflective("java/lang/IllegalArgumentException", "not a field");
  return m->addr;
}

int64_t jc_reflect_member_type(int64_t member) {
  jc_member *m = member_of(member);
  const char *d = m->desc;
  const char *paren = strchr(d, ')');
  if (paren != NULL) d = paren + 1;
  jc_class *k = class_for_desc(d);
  return k == NULL ? 0 : (int64_t)(intptr_t)k;
}

int64_t jc_member_getExceptionTypes(int64_t member) {
  if (member == 0) jc_throw_null();
  jc_member *m = member_of(member);
  int32_t count = m->exception_count;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < count; i++) {
    jc_class *ex = m->exceptions != NULL ? m->exceptions[i] : NULL;
    *(int64_t *)(a->data + (size_t)i * 8) = ex == NULL ? 0 : (int64_t)(intptr_t)ex;
  }
  return arr;
}

int64_t jc_reflect_member_params(int64_t member) {
  jc_member *m = member_of(member);
  const char *d = strchr(m->desc, '(');
  int32_t count = 0;
  if (d != NULL) {
    const char *p = d + 1;
    while (*p != 0 && *p != ')') {
      while (*p == '[') p++;
      if (*p == 'L') {
        while (*p != 0 && *p != ';') p++;
        if (*p == ';') p++;
      } else if (*p != 0) {
        p++;
      }
      count++;
    }
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t i = 0;
  if (d != NULL) {
    const char *p = d + 1;
    while (*p != 0 && *p != ')') {
      const char *start = p;
      while (*p == '[') p++;
      if (*p == 'L') {
        while (*p != 0 && *p != ';') p++;
        if (*p == ';') p++;
      } else if (*p != 0) {
        p++;
      }
      char buf[256];
      int32_t n = (int32_t)(p - start);
      if (n > 255) n = 255;
      for (int32_t j = 0; j < n; j++) buf[j] = start[j];
      buf[n] = 0;
      jc_class *k = class_for_desc(buf);
      *(int64_t *)(a->data + (size_t)i * 8) = k == NULL ? 0 : (int64_t)(intptr_t)k;
      i++;
    }
  }
  return arr;
}

int32_t jc_reflect_member_param_count(int64_t member) {
  jc_member *m = member_of(member);
  const char *d = strchr(m->desc, '(');
  int32_t count = 0;
  if (d == NULL) return 0;
  for (const char *p = d + 1; *p != 0 && *p != ')'; count++) {
    while (*p == '[') p++;
    if (*p == 'L') {
      while (*p != 0 && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p != 0) {
      p++;
    }
  }
  return count;
}

static jc_parameter_impl *parameter_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_parameter_impl *)(intptr_t)o;
}

static const char *parameter_real_name(jc_member *m, int32_t i) {
  if (m == NULL || m->param_names == NULL) return NULL;
  if (i < 0 || i >= m->param_count) return NULL;
  const char *n = m->param_names[i];
  if (n == NULL || n[0] == '\0') return NULL;
  return n;
}

static int32_t parameter_access_flags(jc_member *m, int32_t i) {
  if (m == NULL || m->param_access == NULL || i < 0 || i >= m->param_count) return 0;
  return m->param_access[i];
}

int64_t jc_reflect_member_getParameters(int64_t member) {
  if (member == 0) jc_throw_null();
  jc_member *m = member_of(member);
  int32_t count = jc_reflect_member_param_count(member);
  jc_class *arrk = jc_class_for_name("[Ljava/lang/reflect/Parameter;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  jc_class *pk = jc_class_for_name("java/lang/reflect/Parameter");
  for (int32_t i = 0; i < count; i++) {
    jc_parameter_impl *p = (jc_parameter_impl *)jc_alloc(pk);
    p->member = member;
    p->index = i;
    p->_pad = 0;
    *(int64_t *)(a->data + (size_t)i * 8) = (int64_t)(intptr_t)p;
  }
  (void)m;
  return (int64_t)(intptr_t)a;
}

int64_t jc_reflect_parameter_getName(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  jc_member *m = member_of(p->member);
  const char *n = parameter_real_name(m, p->index);
  if (n != NULL) return str_new(n);
  char buf[32];
  snprintf(buf, sizeof buf, "arg%d", p->index);
  return str_new(buf);
}

int32_t jc_reflect_parameter_isNamePresent(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  return parameter_real_name(member_of(p->member), p->index) != NULL;
}

int32_t jc_reflect_parameter_getModifiers(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  return parameter_access_flags(member_of(p->member), p->index);
}

int32_t jc_reflect_parameter_isImplicit(int64_t param) {
  return (jc_reflect_parameter_getModifiers(param) & 0x8000) != 0;
}

int32_t jc_reflect_parameter_isSynthetic(int64_t param) {
  return (jc_reflect_parameter_getModifiers(param) & 0x1000) != 0;
}

int32_t jc_reflect_parameter_isVarArgs(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  jc_member *m = member_of(p->member);
  int32_t n = jc_reflect_member_param_count(p->member);
  return (m->access & 0x0080) != 0 && p->index == n - 1;
}

int64_t jc_reflect_parameter_getDeclaringExecutable(int64_t param) {
  return parameter_of(param)->member;
}

int64_t jc_reflect_parameter_getType(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  int64_t arr = jc_reflect_member_params(p->member);
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (p->index < 0 || p->index >= a->length) return 0;
  return *(int64_t *)(a->data + (size_t)p->index * 8);
}

int64_t jc_reflect_parameter_getParameterizedType(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  int64_t arr = jc_member_getGenericParameterTypes(p->member);
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (p->index < 0 || p->index >= a->length) return 0;
  return *(int64_t *)(a->data + (size_t)p->index * 8);
}

int64_t jc_reflect_parameter_getAnnotatedType(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  int64_t arr = jc_member_getAnnotatedParameterTypes(p->member);
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (p->index < 0 || p->index >= a->length) return 0;
  return *(int64_t *)(a->data + (size_t)p->index * 8);
}

static const char *java_modifier_string(int32_t mod, char *buf, size_t cap) {
  static const struct { int32_t bit; const char *name; } flags[] = {
    {0x0001, "public"}, {0x0004, "protected"}, {0x0002, "private"},
    {0x0400, "abstract"}, {0x0008, "static"}, {0x0010, "final"},
    {0x0080, "transient"}, {0x0040, "volatile"}, {0x0020, "synchronized"},
    {0x0100, "native"}, {0x0800, "strictfp"},
  };
  size_t n = 0;
  buf[0] = 0;
  for (size_t i = 0; i < sizeof flags / sizeof flags[0]; i++) {
    if ((mod & flags[i].bit) == 0) continue;
    if (n > 0 && n + 1 < cap) buf[n++] = ' ';
    const char *s = flags[i].name;
    for (size_t j = 0; s[j] && n + 1 < cap; j++) buf[n++] = s[j];
  }
  buf[n] = 0;
  return buf;
}

int64_t jc_reflect_parameter_toString(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  int64_t name = jc_reflect_parameter_getName(param);
  int64_t type = jc_reflect_parameter_getParameterizedType(param);
  int64_t tname = jc_type_getTypeName(type);
  char *tn = to_utf8(tname);
  char *nm = to_utf8(name);
  char modbuf[128];
  const char *modstr = java_modifier_string(jc_reflect_parameter_getModifiers(param), modbuf, sizeof modbuf);
  char typebuf[1024];
  snprintf(typebuf, sizeof typebuf, "%s", tn ? tn : "");
  if (jc_reflect_parameter_isVarArgs(param)) {
    size_t tl = strlen(typebuf);
    if (tl >= 2 && strcmp(typebuf + tl - 2, "[]") == 0) {
      typebuf[tl - 2] = '.'; typebuf[tl - 1] = '.';
      typebuf[tl] = '.'; typebuf[tl + 1] = '\0';
    }
  }
  char buf[1024];
  if (jc_reflect_parameter_getModifiers(param) != 0) {
    snprintf(buf, sizeof buf, "%s %s %s", modstr, typebuf, nm ? nm : "");
  } else {
    snprintf(buf, sizeof buf, "%s %s", typebuf, nm ? nm : "");
  }
  return str_new(buf);
}

static int same_member(jc_member *a, jc_member *b) {
  if (a == b) return 1;
  if (a == NULL || b == NULL) return 0;
  if (a->kind != b->kind) return 0;
  if (a->name == NULL || b->name == NULL || strcmp(a->name, b->name) != 0) return 0;
  if (a->desc == NULL || b->desc == NULL || strcmp(a->desc, b->desc) != 0) return 0;
  if (a->cls == b->cls) return 1;
  if (a->cls == NULL || b->cls == NULL) return 0;
  return strcmp(a->cls->name, b->cls->name) == 0;
}

int32_t jc_reflect_parameter_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a);
  jc_class *kb = jc_class_of(b);
  if (ka == NULL || kb == NULL) return 0;
  if (strcmp(ka->name, "java/lang/reflect/Parameter") != 0 ||
      strcmp(kb->name, "java/lang/reflect/Parameter") != 0) return 0;
  jc_parameter_impl *pa = (jc_parameter_impl *)(intptr_t)a;
  jc_parameter_impl *pb = (jc_parameter_impl *)(intptr_t)b;
  if (pa->index != pb->index) return 0;
  return same_member(member_of(pa->member), member_of(pb->member));
}

int32_t jc_reflect_parameter_hashCode(int64_t param) {
  jc_parameter_impl *p = parameter_of(param);
  jc_member *m = member_of(p->member);
  uint32_t h = (uint32_t)p->index * 31u;
  if (m->desc != NULL) {
    for (const char *s = m->desc; *s; s++) h = h * 31u + (uint8_t)*s;
  }
  if (m->cls != NULL && m->cls->name != NULL) {
    for (const char *s = m->cls->name; *s; s++) h = h * 31u + (uint8_t)*s;
  }
  return (int32_t)h;
}

static jc_record_component_impl *record_component_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_record_component_impl *)(intptr_t)o;
}

int32_t jc_reflect_class_isRecord(int64_t cls) {
  if (cls == 0) return 0;
  return ((jc_class *)(intptr_t)cls)->has_record != 0;
}

int64_t jc_reflect_class_getRecordComponents(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!k->has_record) return 0;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/reflect/RecordComponent;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  int32_t count = k->record_components_count;
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  jc_class *rck = jc_class_for_name("java/lang/reflect/RecordComponent");
  for (int32_t i = 0; i < count; i++) {
    const jc_record_component *src = &k->record_components[i];
    jc_record_component_impl *rc = (jc_record_component_impl *)jc_alloc(rck);
    rc->owner = k;
    rc->name = src->name;
    rc->desc = src->desc;
    rc->sig = src->sig;
    *(int64_t *)(a->data + (size_t)i * 8) = (int64_t)(intptr_t)rc;
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_reflect_record_component_getName(int64_t o) {
  jc_record_component_impl *rc = record_component_of(o);
  return str_new(rc->name != NULL ? rc->name : "");
}

int64_t jc_reflect_record_component_getType(int64_t o) {
  jc_record_component_impl *rc = record_component_of(o);
  jc_class *k = class_for_desc(rc->desc);
  return k == NULL ? 0 : (int64_t)(intptr_t)k;
}

int64_t jc_reflect_record_component_getGenericSignature(int64_t o) {
  jc_record_component_impl *rc = record_component_of(o);
  if (rc->sig == NULL || rc->sig[0] == '\0') return 0;
  return str_new(rc->sig);
}

int64_t jc_reflect_record_component_getDeclaringRecord(int64_t o) {
  jc_record_component_impl *rc = record_component_of(o);
  return (int64_t)(intptr_t)rc->owner;
}

int64_t jc_reflect_record_component_getAccessor(int64_t o) {
  jc_record_component_impl *rc = record_component_of(o);
  if (rc->owner == NULL || rc->name == NULL || rc->desc == NULL) return 0;
  char desc[512];
  snprintf(desc, sizeof desc, "()%s", rc->desc);
  return jc_reflect_member_by_desc((int64_t)(intptr_t)rc->owner, rc->name, desc);
}

int64_t jc_reflect_record_component_toString(int64_t o) {
  jc_record_component_impl *rc = record_component_of(o);
  int64_t type = jc_reflect_record_component_getType(o);
  int64_t tname = jc_type_getTypeName(type);
  char *tn = to_utf8(tname);
  char buf[1024];
  snprintf(buf, sizeof buf, "%s %s", tn ? tn : "", rc->name ? rc->name : "");
  return str_new(buf);
}

int32_t jc_class_isPrimitive(int64_t cls) {
  if (cls == 0) return 0;
  const char *n = ((jc_class *)(intptr_t)cls)->name;
  return strcmp(n, "boolean") == 0 || strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 ||
         strcmp(n, "short") == 0 || strcmp(n, "int") == 0 || strcmp(n, "long") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0 || strcmp(n, "void") == 0;
}

static char primitive_descriptor(const char *n) {
  if (strcmp(n, "boolean") == 0) return 'Z';
  if (strcmp(n, "byte") == 0) return 'B';
  if (strcmp(n, "char") == 0) return 'C';
  if (strcmp(n, "short") == 0) return 'S';
  if (strcmp(n, "int") == 0) return 'I';
  if (strcmp(n, "long") == 0) return 'J';
  if (strcmp(n, "float") == 0) return 'F';
  if (strcmp(n, "double") == 0) return 'D';
  return 0;
}

static int32_t primitive_size_from_desc(char c) {
  switch (c) {
    case 'Z': case 'B': return 1;
    case 'C': case 'S': return 2;
    case 'I': case 'F': return 4;
    case 'J': case 'D': return 8;
  }
  return 8;
}

/* Reflection primitive kinds in Array.getX/setX order:
 * 0 Z, 1 B, 2 C, 3 S, 4 I, 5 J, 6 F, 7 D. */
static int32_t reflect_prim_kind(char desc) {
  switch (desc) {
    case 'Z': return 0;
    case 'B': return 1;
    case 'C': return 2;
    case 'S': return 3;
    case 'I': return 4;
    case 'J': return 5;
    case 'F': return 6;
    case 'D': return 7;
  }
  return -1;
}

static char reflect_prim_desc(int32_t kind) {
  static const char descs[] = "ZBCSIJFD";
  if (kind < 0 || kind > 7) return 0;
  return descs[kind];
}

static int32_t reflect_prim_widens(int32_t src, int32_t dst) {
  if (src < 0 || dst < 0) return 0;
  if (src == dst) return 1;
  switch (src) {
    case 1: return dst == 3 || dst == 4 || dst == 5 || dst == 6 || dst == 7; /* byte */
    case 2: return dst == 4 || dst == 5 || dst == 6 || dst == 7;             /* char */
    case 3: return dst == 4 || dst == 5 || dst == 6 || dst == 7;             /* short */
    case 4: return dst == 5 || dst == 6 || dst == 7;                        /* int */
    case 5: return dst == 6 || dst == 7;                                    /* long */
    case 6: return dst == 7;                                                /* float */
    default: return 0; /* boolean only widens to itself */
  }
}

static int32_t reflect_el_kind(int32_t kind) {
  static const int32_t els[] = {JC_EL_BOOLEAN, JC_EL_BYTE, JC_EL_CHAR, JC_EL_SHORT,
                                JC_EL_INT, JC_EL_LONG, JC_EL_FLOAT, JC_EL_DOUBLE};
  if (kind < 0 || kind > 7) return JC_EL_REF;
  return els[kind];
}

static int64_t reflect_prim_convert(int32_t src, int64_t v, int32_t dst) {
  if (src == dst) return v;
  if (src == 6) { /* float bits -> double bits */
    float f;
    uint32_t u = (uint32_t)v;
    memcpy(&f, &u, 4);
    double d = (double)f;
    int64_t out;
    memcpy(&out, &d, 8);
    return out;
  }
  int64_t n = v;
  switch (src) {
    case 0: n = v != 0; break;
    case 1: n = (int8_t)v; break;
    case 2: n = (uint16_t)v; break;
    case 3: n = (int16_t)v; break;
    case 4: n = (int32_t)v; break;
    default: break;
  }
  if (dst == 6) { /* integer -> float bits */
    float f = (float)n;
    uint32_t u;
    memcpy(&u, &f, 4);
    return (int64_t)u;
  }
  if (dst == 7) { /* integer -> double bits */
    double d = (double)n;
    int64_t out;
    memcpy(&out, &d, 8);
    return out;
  }
  switch (dst) {
    case 0: return n != 0;
    case 1: return (int8_t)n;
    case 2: return (uint16_t)n;
    case 3: return (int16_t)n;
    case 4: return (int32_t)n;
    case 5: return n;
  }
  return n;
}

int64_t jc_array_newInstance(int64_t cls, int32_t len) {
  if (cls == 0) jc_throw_null();
  const char *n = ((jc_class *)(intptr_t)cls)->name;
  if (strcmp(n, "void") == 0) {
    throw_reflective("java/lang/IllegalArgumentException", NULL);
    return 0;
  }
  char prim = primitive_descriptor(n);
  int32_t size = prim != 0 ? primitive_size_from_desc(prim) : 8;
  char arrName[300];
  if (n[0] == '[') {
    snprintf(arrName, sizeof arrName, "[%s", n);
  } else if (prim != 0) {
    snprintf(arrName, sizeof arrName, "[%c", prim);
  } else {
    snprintf(arrName, sizeof arrName, "[L%s;", n);
  }
  jc_class *arrk = jc_class_for_name(arrName);
  if (arrk == NULL) arrk = jc_intern_array_class(arrName);
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  return (int64_t)(intptr_t)jc_newarray(arrk, len, size);
}

static int64_t jc_array_dims_alloc(const char *baseDesc, int32_t ndims, int32_t level,
                                   const int32_t *dims) {
  char arrName[512];
  size_t pos = 0;
  for (int32_t i = level; i < ndims && pos + 1 < sizeof arrName; i++) arrName[pos++] = '[';
  for (size_t i = 0; baseDesc[i] != 0 && pos + 1 < sizeof arrName; i++) arrName[pos++] = baseDesc[i];
  arrName[pos] = 0;
  jc_class *arrk = jc_class_for_name(arrName);
  if (arrk == NULL) arrk = jc_intern_array_class(arrName);
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  int32_t elemSize = 8;
  if (level == ndims - 1 && baseDesc[0] != '[')
    elemSize = baseDesc[0] == 'L' ? 8 : primitive_size_from_desc(baseDesc[0]);
  jc_array *a = (jc_array *)jc_newarray(arrk, dims[level], elemSize);
  if (level < ndims - 1 && a->length > 0) {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++)
      slots[i] = jc_array_dims_alloc(baseDesc, ndims, level + 1, dims);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_array_newInstance_dims(int64_t cls, int64_t dimsArr) {
  if (cls == 0 || dimsArr == 0) jc_throw_null();
  jc_class *base = (jc_class *)(intptr_t)cls;
  if (base->name != NULL && strcmp(base->name, "void") == 0) {
    throw_reflective("java/lang/IllegalArgumentException", NULL);
    return 0;
  }
  jc_array *da = (jc_array *)(intptr_t)dimsArr;
  if (da->length <= 0) {
    throw_reflective("java/lang/IllegalArgumentException", "zero dimensions");
    return 0;
  }
  int32_t *dims = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)da->length);
  for (int32_t i = 0; i < da->length; i++) {
    int32_t d = *(int32_t *)(da->data + (size_t)i * (size_t)da->elem_size);
    if (d < 0) {
      throw_reflective("java/lang/NegativeArraySizeException", "negative array size");
      return 0;
    }
    dims[i] = d;
  }
  const char *n = base->name;
  char prim = primitive_descriptor(n);
  char baseDesc[300];
  if (n[0] == '[') {
    snprintf(baseDesc, sizeof baseDesc, "%s", n);
  } else if (prim != 0) {
    baseDesc[0] = prim;
    baseDesc[1] = 0;
  } else {
    snprintf(baseDesc, sizeof baseDesc, "L%s;", n);
  }
  return jc_array_dims_alloc(baseDesc, da->length, 0, dims);
}

int64_t jc_reflect_array_get_prim(int64_t arr, int32_t idx, int32_t kind) {
  if (arr == 0) jc_throw_null();
  jc_class *ak = jc_class_of(arr);
  if (ak == NULL || ak->kind != JC_KIND_ARRAY || ak->name == NULL || ak->name[0] != '[') {
    throw_reflective("java/lang/IllegalArgumentException", "Argument is not an array");
    return 0;
  }
  if (kind < 0 || kind > 7) return 0;
  int32_t src = reflect_prim_kind(ak->name[1]);
  if (src < 0 || !reflect_prim_widens(src, kind)) {
    throw_reflective("java/lang/IllegalArgumentException", "array has wrong component type");
    return 0;
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t raw = jc_arr_load(a, idx, reflect_el_kind(src));
  return reflect_prim_convert(src, raw, kind);
}

void jc_reflect_array_set_prim(int64_t arr, int32_t idx, int64_t v, int32_t kind) {
  if (arr == 0) jc_throw_null();
  jc_class *ak = jc_class_of(arr);
  if (ak == NULL || ak->kind != JC_KIND_ARRAY || ak->name == NULL || ak->name[0] != '[') {
    throw_reflective("java/lang/IllegalArgumentException", "Argument is not an array");
    return;
  }
  if (kind < 0 || kind > 7) return;
  int32_t dst = reflect_prim_kind(ak->name[1]);
  if (dst < 0 || !reflect_prim_widens(kind, dst)) {
    throw_reflective("java/lang/IllegalArgumentException", "array has wrong component type");
    return;
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t converted = reflect_prim_convert(kind, v, dst);
  jc_arr_store(a, idx, converted, reflect_el_kind(dst));
}

int64_t jc_array_get(int64_t arr, int32_t idx) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  const char *n = a->klass != NULL ? a->klass->name : "[Ljava/lang/Object;";
  char t = n[0] == '[' ? n[1] : 'L';
  int32_t kind = 5;
  switch (t) {
    case 'Z': kind = 0; break;
    case 'B': kind = 0; break;
    case 'C': kind = 1; break;
    case 'S': kind = 2; break;
    case 'I': kind = 3; break;
    case 'J': kind = 4; break;
    case 'F': kind = 6; break;
    case 'D': kind = 7; break;
    default: return jc_arr_load(a, idx, 5);
  }
  int64_t raw = jc_arr_load(a, idx, kind);
  jc_class *box = box_class_for(t);
  return box == NULL ? raw : jc_box(box, raw);
}

void jc_array_set(int64_t arr, int32_t idx, int64_t v) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  const char *n = a->klass != NULL ? a->klass->name : "[Ljava/lang/Object;";
  char t = n[0] == '[' ? n[1] : 'L';
  int32_t kind = 5;
  switch (t) {
    case 'Z': kind = 0; break;
    case 'B': kind = 0; break;
    case 'C': kind = 1; break;
    case 'S': kind = 2; break;
    case 'I': kind = 3; break;
    case 'J': kind = 4; break;
    case 'F': kind = 6; break;
    case 'D': kind = 7; break;
    default:
      jc_arr_store(a, idx, v, 5);
      return;
  }
  jc_arr_store(a, idx, jc_unbox(v), kind);
}



int64_t jc_reflect_getDeclaredField(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t f = find_field((jc_class *)(intptr_t)cls, to_utf8(name), 0);
  if (f == 0) throw_reflective("java/lang/NoSuchFieldException", to_utf8(name));
  return f;
}

int64_t jc_reflect_getField(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t f = find_field((jc_class *)(intptr_t)cls, to_utf8(name), 1);
  if (f == 0) throw_reflective("java/lang/NoSuchFieldException", to_utf8(name));
  return f;
}

int32_t jc_reflect_field_int_caller(int64_t field, int64_t receiver, jc_class *caller) {
  return (int32_t)jc_unbox(jc_reflect_field_get_caller(field, receiver, caller));
}

int64_t jc_reflect_field_long_caller(int64_t field, int64_t receiver, jc_class *caller) {
  return jc_unbox(jc_reflect_field_get_caller(field, receiver, caller));
}

int32_t jc_reflect_field_bool_caller(int64_t field, int64_t receiver, jc_class *caller) {
  return (int32_t)jc_unbox(jc_reflect_field_get_caller(field, receiver, caller));
}

int32_t jc_reflect_field_int(int64_t field, int64_t receiver) {
  return jc_reflect_field_int_caller(field, receiver, NULL);
}

int64_t jc_reflect_field_long(int64_t field, int64_t receiver) {
  return jc_reflect_field_long_caller(field, receiver, NULL);
}

int32_t jc_reflect_field_bool(int64_t field, int64_t receiver) {
  return jc_reflect_field_bool_caller(field, receiver, NULL);
}

void jc_reflect_field_set_int_caller(int64_t field, int64_t receiver, int32_t v,
                                     jc_class *caller) {
  jc_reflect_field_set_caller(field, receiver, jc_box(jc_class_for_name("java/lang/Integer"), v), caller);
}

void jc_reflect_field_set_long_caller(int64_t field, int64_t receiver, int64_t v,
                                      jc_class *caller) {
  jc_reflect_field_set_caller(field, receiver, jc_box(jc_class_for_name("java/lang/Long"), v), caller);
}

void jc_reflect_field_set_bool_caller(int64_t field, int64_t receiver, int32_t v,
                                      jc_class *caller) {
  jc_reflect_field_set_caller(field, receiver, jc_box(jc_class_for_name("java/lang/Boolean"), v), caller);
}

void jc_reflect_field_set_int(int64_t field, int64_t receiver, int32_t v) {
  jc_reflect_field_set_int_caller(field, receiver, v, NULL);
}

void jc_reflect_field_set_long(int64_t field, int64_t receiver, int64_t v) {
  jc_reflect_field_set_long_caller(field, receiver, v, NULL);
}

void jc_reflect_field_set_bool(int64_t field, int64_t receiver, int32_t v) {
  jc_reflect_field_set_bool_caller(field, receiver, v, NULL);
}

int32_t jc_reflect_member_isBridge(int64_t member) {
  return (member_of(member)->access & 0x0040) != 0;
}

int32_t jc_reflect_member_isSynthetic(int64_t member) {
  return (member_of(member)->access & 0x1000) != 0;
}

int32_t jc_reflect_member_isVarArgs(int64_t member) {
  return (member_of(member)->access & 0x0080) != 0;
}

int32_t jc_reflect_member_isDefault(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind != 0) return 0;
  if (m->access & (0x0008 | 0x0400)) return 0; /* static or abstract */
  if (!(m->access & 0x0001)) return 0;         /* default methods are public */
  return m->cls != NULL && (m->cls->access_flags & 0x0200) != 0;
}

int32_t jc_reflect_member_isEnumConstant(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind != 2) return 0;
  return m->cls != NULL && (m->cls->access_flags & 0x4000) != 0 &&
         (m->access & 0x4000) != 0;
}

void jc_reflect_setAccessible(int64_t member, int32_t flag) {
  member_of(member)->accessible = flag ? 1 : 0;
}

int32_t jc_reflect_isAccessible(int64_t member) {
  return member_of(member)->accessible;
}

int32_t jc_reflect_trySetAccessible(int64_t member) {
  member_of(member)->accessible = 1;
  return 1;
}

void jc_reflect_setAccessible_array(int64_t arr, int32_t flag) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t m = *(int64_t *)(a->data + (size_t)i * 8);
    if (m != 0) jc_reflect_setAccessible(m, flag);
  }
}

int32_t jc_modifier_isPrivate(int32_t m) { return (m & 0x0002) != 0; }
int32_t jc_modifier_isProtected(int32_t m) { return (m & 0x0004) != 0; }
int32_t jc_modifier_isFinal(int32_t m) { return (m & 0x0010) != 0; }
int32_t jc_modifier_isSynchronized(int32_t m) { return (m & 0x0020) != 0; }
int32_t jc_modifier_isVolatile(int32_t m) { return (m & 0x0040) != 0; }
int32_t jc_modifier_isNative(int32_t m) { return (m & 0x0100) != 0; }
int32_t jc_modifier_isInterface(int32_t m) { return (m & 0x0200) != 0; }
int32_t jc_modifier_isAbstract(int32_t m) { return (m & 0x0400) != 0; }

int64_t jc_modifier_toString(int32_t m) {
  static const struct { int32_t bit; const char *name; } mods[] = {
    {0x0001, "public"}, {0x0004, "protected"}, {0x0002, "private"},
    {0x0400, "abstract"}, {0x0008, "static"}, {0x0010, "final"},
    {0x0080, "transient"}, {0x0040, "volatile"}, {0x0020, "synchronized"},
    {0x0100, "native"}, {0x0800, "strictfp"}, {0x0200, "interface"},
  };
  char buf[128];
  size_t n = 0;
  for (size_t i = 0; i < sizeof(mods) / sizeof(mods[0]); i++) {
    if ((m & mods[i].bit) == 0) continue;
    if (n > 0) buf[n++] = ' ';
    size_t len = strlen(mods[i].name);
    memcpy(buf + n, mods[i].name, len);
    n += len;
  }
  return jc_string_from_utf8(buf, (int32_t)n);
}

/* Enumerate the static enum-constant fields of a compiled enum class in
 * ordinal order. Returns the total number of constants; when out is non-NULL
 * writes up to max of them. Used by EnumMap/EnumSet. */
int32_t jc_reflect_enum_constants(jc_class *k, int64_t *out, int32_t max) {
  if (k == NULL) return 0;
  ensure_class(k);
  int32_t jdb = jc_jdbc_enum_constants(k, out, max);
  if (jdb >= 0) return jdb;
  const jc_reflect_class *rc = find_class(k);
  if (rc == NULL) {
    int32_t bn = jc_builtin_enum_count(k->name);
    if (bn > 0) {
      if (out != NULL) {
        int32_t lim = bn < max ? bn : max;
        for (int32_t i = 0; i < lim; i++) out[i] = jc_builtin_enum_constant(k->name, i);
      }
      return bn;
    }
    return jc_builtin_enum_constants(k, out, max);
  }
  char desc[512];
  int n = snprintf(desc, sizeof desc, "L%s;", k->name);
  int32_t count = 0;
  for (int32_t i = 0; i < rc->fcount; i++) {
    const jc_reflect_field *rf = &rc->fields[i];
    if ((rf->access & 0x0008) == 0) continue;
    if (strncmp(rf->desc, desc, (size_t)n + 1) != 0) continue;
    int64_t v = rf->addr == 0 ? 0 : jc_static_get_in_ref(k, (void *)(intptr_t)rf->addr);
    if (v == 0) continue;
    if (out != NULL && count < max) out[count] = v;
    count++;
  }
  if (out != NULL && count > 1) {
    int32_t lim = count < max ? count : max;
    for (int32_t i = 1; i < lim; i++) {
      int64_t key = out[i];
      int32_t ko = jc_enum_ordinal(key);
      int32_t j = i - 1;
      while (j >= 0 && jc_enum_ordinal(out[j]) > ko) {
        out[j + 1] = out[j];
        j--;
      }
      out[j + 1] = key;
    }
  }
  return count;
}

/* Call an instance boolean method on a compiled class by name when present.
 * Returns 0 when no matching method was compiled. */
int32_t jc_reflect_call_bool_method(jc_class *k, const char *name, int64_t receiver, int64_t arg) {
  if (k == NULL) return 0;
  const jc_reflect_class *rc = find_class(k);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (rm->ctor) continue;
    if (strcmp(rm->name, name) != 0) continue;
    if (rm->fn == NULL) continue;
    int64_t r = ((int64_t (*)(int64_t, int64_t))rm->fn)(receiver, arg);
    return r != 0;
  }
  return 0;
}

int32_t jc_reflect_has_instance_method(jc_class *k, const char *name) {
  if (k == NULL) return 0;
  const jc_reflect_class *rc = find_class(k);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (!rm->ctor && strcmp(rm->name, name) == 0) return 1;
  }
  return 0;
}

/* jc_reflect_field_lookup resolves a declared (or inherited, when supers is
 * set) field for the atomic field-updater and VarHandle runtime support. */
int32_t jc_reflect_field_lookup(jc_class *cls, const char *name, int32_t supers,
                                int32_t *out_static, int32_t *out_offset,
                                int64_t *out_addr, const char **out_desc,
                                int32_t *out_access) {
  if (cls == NULL || name == NULL) return 0;
  for (jc_class *c = cls; c != NULL; c = supers ? c->super : NULL) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->fcount; i++) {
        const jc_reflect_field *rf = &rc->fields[i];
        if (strcmp(rf->name, name) != 0) continue;
        if (out_static) *out_static = (rf->access & 0x0008) != 0;
        if (out_offset) *out_offset = rf->offset;
        if (out_addr) *out_addr = rf->addr;
        if (out_desc) *out_desc = rf->desc;
        if (out_access) *out_access = rf->access;
        return 1;
      }
    }
    if (!supers) break;
  }
  return 0;
}

/* Exported access-control and method/field resolution helpers for the
 * MethodHandles runtime (jc_invoke.c). */
int32_t jc_reflect_same_nest(jc_class *a, jc_class *b) {
  return class_same_nest(a, b);
}

int32_t jc_reflect_same_package(jc_class *a, jc_class *b) {
  if (a == NULL || b == NULL || a->name == NULL || b->name == NULL) return 0;
  return same_package_name(a->name, b->name);
}

int32_t jc_reflect_class_accessible(jc_class *k, jc_class *caller) {
  return class_accessible(k, caller);
}

int32_t jc_reflect_member_accessible_flags(jc_class *decl, int32_t access,
                                           jc_class *caller, jc_class *receiver_cls) {
  if (caller == NULL) return 1;
  if (decl == NULL) return 1;
  if (!class_accessible(decl, caller)) return 0;
  uint16_t flags = (uint16_t)access;
  if (flags & 0x0001) return 1;
  if (flags & 0x0002) return decl == caller || class_same_nest(decl, caller);
  int32_t same_pkg = same_package_name(decl->name, caller->name);
  if (flags & 0x0004) {
    if (same_pkg) return 1;
    if (!class_is_subclass_of(caller, decl)) return 0;
    if (receiver_cls != NULL && !class_is_subclass_of(receiver_cls, caller)) return 0;
    return 1;
  }
  return same_pkg;
}

int32_t jc_reflect_lookup_method(jc_class *cls, const char *name, const char *desc,
                                 int32_t supers, int32_t allow_ctor,
                                 jc_reflect_method_info *out) {
  if (cls == NULL || name == NULL || desc == NULL) return 0;
  for (jc_class *c = cls; c != NULL; c = supers ? c->super : NULL) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->mcount; i++) {
        const jc_reflect_method *rm = &rc->methods[i];
        if (!allow_ctor && rm->ctor) continue;
        if (strcmp(rm->name, name) != 0) continue;
        if (strcmp(rm->desc, desc) != 0) continue;
        if (out != NULL) {
          out->declaring = c;
          out->fn = rm->fn;
          out->access = rm->access;
          out->pcount = rm->pcount;
          out->ctor = rm->ctor;
          out->is_static = (rm->access & 0x0008) != 0;
        }
        return 1;
      }
    }
    if (!supers) break;
  }
  return 0;
}

int32_t jc_reflect_field_lookup_decl(jc_class *cls, const char *name, int32_t supers,
                                     jc_class **out_decl, int32_t *out_static,
                                     int32_t *out_offset, int64_t *out_addr,
                                     const char **out_desc, int32_t *out_access) {
  if (cls == NULL || name == NULL) return 0;
  for (jc_class *c = cls; c != NULL; c = supers ? c->super : NULL) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->fcount; i++) {
        const jc_reflect_field *rf = &rc->fields[i];
        if (strcmp(rf->name, name) != 0) continue;
        if (out_decl) *out_decl = c;
        if (out_static) *out_static = (rf->access & 0x0008) != 0;
        if (out_offset) *out_offset = rf->offset;
        if (out_addr) *out_addr = rf->addr;
        if (out_desc) *out_desc = rf->desc;
        if (out_access) *out_access = rf->access;
        return 1;
      }
    }
    if (!supers) break;
  }
  return 0;
}

int64_t jc_unsafe_objectFieldOffset(int64_t field) {
  jc_member *m = member_of(field);
  if (m->kind != 2 || (m->access & 0x0008) != 0)
    throw_reflective("java/lang/IllegalArgumentException", "not an instance field");
  return (int64_t)m->offset;
}

int64_t jc_unsafe_objectFieldOffsetName(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t field = find_field((jc_class *)(intptr_t)cls, to_utf8(name), 0);
  if (field == 0) {
    throw_reflective("java/lang/InternalError", NULL);
    return 0;
  }
  jc_member *m = member_of(field);
  if (m->kind != 2)
    throw_reflective("java/lang/IllegalArgumentException", "not a field");
  if ((m->access & 0x0008) != 0)
    return jc_unsafe_staticFieldOffset(field);
  return jc_unsafe_objectFieldOffset(field);
}

int64_t jc_unsafe_staticFieldOffset(int64_t field) {
  jc_member *m = member_of(field);
  if (m->kind != 2 || (m->access & 0x0008) == 0)
    throw_reflective("java/lang/IllegalArgumentException", "not a static field");
  return m->addr;
}

int64_t jc_unsafe_staticFieldBase(int64_t field) {
  jc_member *m = member_of(field);
  if (m->kind != 2 || (m->access & 0x0008) == 0)
    throw_reflective("java/lang/IllegalArgumentException", "not a static field");
  return (int64_t)(intptr_t)m->cls;
}

/* Reflection helpers used by the object serialization runtime. */
static void *lookup_method_fn(jc_class *start, const char *name, const char *desc,
                              int32_t supers, int32_t allow_ctor) {
  for (jc_class *c = start; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->mcount; i++) {
        const jc_reflect_method *rm = &rc->methods[i];
        if (!allow_ctor && rm->ctor) continue;
        if (rm->access & 0x0008) continue; /* static */
        if (c != start && (rm->access & 0x0002)) continue; /* private not inherited */
        if (strcmp(rm->name, name) != 0 || strcmp(rm->desc, desc) != 0) continue;
        if (rm->fn == NULL) continue;
        return rm->fn;
      }
    }
    if (!supers) break;
  }
  return NULL;
}

int32_t jc_reflect_call_void1_on(jc_class *cls, int64_t obj, const char *name,
                                 const char *desc, int64_t arg) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 0, 0);
  if (fn == NULL) return 0;
  ((void (*)(int64_t, int64_t))fn)(obj, arg);
  return 1;
}

int32_t jc_reflect_call_obj0(jc_class *cls, int64_t obj, const char *name,
                             const char *desc, int64_t *out) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 1, 0);
  if (fn == NULL) return 0;
  int64_t v = ((int64_t (*)(int64_t))fn)(obj);
  if (out != NULL) *out = v;
  return 1;
}

int32_t jc_reflect_call_void0(jc_class *cls, int64_t obj, const char *name,
                              const char *desc) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 1, 0);
  if (fn == NULL) return 0;
  ((void (*)(int64_t))fn)(obj);
  return 1;
}

int32_t jc_reflect_call_obj1_on(jc_class *cls, int64_t obj, const char *name,
                                const char *desc, int64_t arg, int64_t *out) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 1, 0);
  if (fn == NULL) return 0;
  int64_t v = ((int64_t (*)(int64_t, int64_t))fn)(obj, arg);
  if (out != NULL) *out = v;
  return 1;
}

int32_t jc_reflect_has_method(jc_class *cls, const char *name, const char *desc,
                              int32_t supers) {
  if (cls == NULL) return 0;
  return lookup_method_fn(cls, name, desc, supers, 0) != NULL;
}

int32_t jc_reflect_static_field_value(jc_class *cls, const char *name,
                                      const char *desc, int64_t *out) {
  if (cls == NULL || name == NULL) return 0;
  ensure_class(cls);
  const jc_reflect_class *rc = find_class(cls);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->fcount; i++) {
    const jc_reflect_field *rf = &rc->fields[i];
    if ((rf->access & 0x0008) == 0) continue;
    if (rf->addr == 0) continue;
    if (strcmp(rf->name, name) != 0) continue;
    if (desc != NULL && strcmp(rf->desc, desc) != 0) continue;
    if (out != NULL) {
      if (rf->desc != NULL && (rf->desc[0] == 'L' || rf->desc[0] == '['))
        *out = jc_static_get_in_ref(cls, (void *)(intptr_t)rf->addr);
      else
        *out = *(int64_t *)(intptr_t)rf->addr;
    }
    return 1;
  }
  return 0;
}

int32_t jc_reflect_new_instance_noarg(jc_class *cls, int64_t *out) {
  if (cls == NULL) return 0;
  jc_ensure_class(cls);
  void *fn = lookup_method_fn(cls, "<init>", "()V", 0, 1);
  if (fn == NULL) return 0;
  void *obj = jc_alloc(cls);
  ((void (*)(int64_t))fn)((int64_t)(intptr_t)obj);
  if (out != NULL) *out = (int64_t)(intptr_t)obj;
  return 1;
}

/* Invoke an accessible no-arg constructor declared directly on cls using an
 * already-allocated receiver. Used by deserialization to initialize the first
 * non-serializable superclass of a deserialized object. */
int32_t jc_reflect_call_ctor_noarg_on(jc_class *cls, int64_t obj) {
  if (cls == NULL || obj == 0) return 0;
  jc_ensure_class(cls);
  const jc_reflect_class *rc = find_class(cls);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (!rm->ctor || rm->fn == NULL) continue;
    if (rm->access & (0x0002 | 0x0008)) continue; /* private or static */
    if (strcmp(rm->name, "<init>") != 0 || strcmp(rm->desc, "()V") != 0) continue;
    ((void (*)(int64_t))rm->fn)(obj);
    return 1;
  }
  return 0;
}
