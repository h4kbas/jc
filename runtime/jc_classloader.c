/* java.lang.ClassLoader hierarchy, URLClassLoader and jar/directory loading. */
#include "jc.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum {
  JC_LOADER_DEFAULT = 0,
  JC_LOADER_SYSTEM = 1,
  JC_LOADER_URL = 2,
  JC_LOADER_PLATFORM = 3
};

typedef struct jc_loaded_entry {
  jc_class *klass;
  struct jc_loaded_entry *next;
} jc_loaded_entry;

typedef struct load_gate {
  char *name;
  int32_t busy;
  int32_t depth;
  pthread_t owner;
  pthread_cond_t cv;
  struct load_gate *next;
} load_gate;

struct jc_loader_state {
  int64_t obj;            /* loader object; cycle is not globally rooted */
  int64_t parent;         /* parent loader, kept alive while this loader lives */
  int64_t urls;           /* java.net.URL[] */
  int64_t name;           /* Java String loader name, or 0 for unnamed */
  int32_t kind;
  int32_t closed;
  int32_t module_first;
  int32_t _pad;
  jc_loaded_entry *loaded;/* delegation/duplicate record for this loader */
  jc_class_meta *classes; /* clone and runtime-array metadata owned here */
  load_gate *gates;       /* per-loader/name load serialisation gates */
  jc_method_area area;    /* method area allocations released with this loader */
  char **raw_paths;       /* append-only jar/dir search paths without URL class */
  int32_t raw_path_count;
  int32_t raw_path_cap;
  void *aux[JC_LOADER_AUX_COUNT];
};

typedef struct jc_static_slot {
  void *addr;
  int64_t value;
  int32_t is_ref;
  int32_t _pad;
  struct jc_static_slot *next;
} jc_static_slot;

typedef struct jc_static_init_entry {
  void *addr;
  int64_t value;
  int32_t is_ref;
  int32_t _pad;
  struct jc_static_init_entry *next;
} jc_static_init_entry;

/* C-heap registry used only for pointer membership checks.  It is deliberately
   not GC-scanned so it never keeps classes or loaders alive. */
typedef struct jc_meta_entry {
  void *ptr;
  struct jc_loader_state *owner;
  struct jc_meta_entry *next;
} jc_meta_entry;

static jc_loader_state *g_bootstrap_state;
static jc_static_init_entry *g_static_inits;
static jc_meta_entry *g_meta_entries;
static int64_t g_platform_loader;
static int64_t g_system_loader;
int32_t jc_has_custom_loaders;
static JC_THREAD_LOCAL int64_t g_active_loader;
static int64_t g_runtime_loaded;
static int64_t g_runtime_total;
static int64_t g_runtime_unloaded;
static pthread_mutex_t g_loader_mu;
static pthread_once_t g_loader_mu_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t g_gate_mu = PTHREAD_MUTEX_INITIALIZER;
static int64_t platform_loader_obj(void);
static int64_t system_loader_obj(void);

static void init_loader_mutex(void) {
  pthread_mutexattr_t attr;
  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(&g_loader_mu, &attr);
  pthread_mutexattr_destroy(&attr);
}

static void loader_lock(void) {
  pthread_once(&g_loader_mu_once, init_loader_mutex);
  pthread_mutex_lock(&g_loader_mu);
}

static void loader_unlock(void) {
  pthread_mutex_unlock(&g_loader_mu);
}

static jc_loader_state **loader_state_slot(int64_t obj) {
  if (obj == 0) return NULL;
  jc_class *k = jc_class_of(obj);
  if (k == NULL || k->size < 16) return NULL;
  return (jc_loader_state **)((char *)(intptr_t)obj + 8);
}

static jc_loader_state *find_state_unlocked(int64_t obj) {
  jc_loader_state **slot = loader_state_slot(obj);
  return slot != NULL ? *slot : NULL;
}

static void meta_registry_add_locked(void *ptr, jc_loader_state *owner) {
  jc_meta_entry *e = (jc_meta_entry *)malloc(sizeof(jc_meta_entry));
  if (e == NULL) return;
  e->ptr = ptr;
  e->owner = owner;
  e->next = g_meta_entries;
  g_meta_entries = e;
}

static void meta_registry_remove_owner_locked(jc_loader_state *owner) {
  jc_meta_entry **pp = &g_meta_entries;
  while (*pp != NULL) {
    if ((*pp)->owner == owner) {
      jc_meta_entry *dead = *pp;
      *pp = dead->next;
      free(dead);
    } else {
      pp = &(*pp)->next;
    }
  }
}

static int32_t meta_registry_has(void *ptr) {
  if (ptr == NULL) return 0;
  loader_lock();
  int32_t found = 0;
  for (jc_meta_entry *e = g_meta_entries; e != NULL; e = e->next) {
    if (e->ptr == ptr) { found = 1; break; }
  }
  loader_unlock();
  return found;
}

static void loader_state_finalize(void *obj, void *cd) {
  (void)cd;
  jc_loader_state *st = (jc_loader_state *)obj;
  if (st == NULL) return;
  int64_t loader_obj = st->obj;
  loader_lock();
  meta_registry_remove_owner_locked(st);
  int64_t unloaded = 0;
  for (jc_class_meta *m = st->classes; m != NULL; ) {
    jc_class_meta *next = m->next;
    if (m->runtime_class) {
      unloaded++;
    }
    if (m->cls != NULL) {
      m->cls->meta = NULL;
      if (m->canonical != NULL) {
        m->cls->vtable = NULL;
        m->cls->ifaces = NULL;
      } else {
        m->cls->vtable = NULL;
        m->cls->ifaces = NULL;
        m->cls->interfaces = NULL;
        m->cls->init = NULL;
      }
    }
    jc_dynamic_release_meta(m);
    m->owner = NULL;
    for (jc_static_slot *s = (jc_static_slot *)m->statics; s != NULL; s = s->next) {
      if (s->is_ref && s->value != 0) jc_ref_release(s->value);
    }
    m->statics = NULL;
    m->sign = NULL;
    m->init_rec = NULL;
    m->cp_source = NULL;
    m->cpool = NULL;
    m->reflect_cache = NULL;
    m->next = NULL;
    m = next;
  }
  for (int32_t i = 0; i < st->raw_path_count; i++) free(st->raw_paths[i]);
  free(st->raw_paths);
  st->raw_paths = NULL;
  st->raw_path_count = 0;
  st->raw_path_cap = 0;
  if (unloaded > 0) {
    g_runtime_loaded -= unloaded;
    if (g_runtime_loaded < 0) g_runtime_loaded = 0;
    g_runtime_unloaded += unloaded;
  }
  st->obj = 0;
  st->parent = 0;
  st->urls = 0;
  st->loaded = NULL;
  st->classes = NULL;
  st->gates = NULL;
  for (int i = 0; i < JC_LOADER_AUX_COUNT; i++) st->aux[i] = NULL;
  jc_method_area_release(&st->area);
  loader_unlock();
  jc_dynamic_unregister_loader(loader_obj);
}

static jc_loader_state *bootstrap_state_unlocked(void) {
  if (g_bootstrap_state == NULL) {
    g_bootstrap_state = (jc_loader_state *)GC_MALLOC(sizeof(jc_loader_state));
    memset(g_bootstrap_state, 0, sizeof *g_bootstrap_state);
    g_bootstrap_state->kind = JC_LOADER_SYSTEM;
  }
  return g_bootstrap_state;
}

static jc_loader_state *new_state_unlocked(int64_t obj, int32_t kind, int64_t parent) {
  if (kind != JC_LOADER_SYSTEM && kind != JC_LOADER_PLATFORM)
    __atomic_store_n(&jc_has_custom_loaders, 1, __ATOMIC_RELEASE);
  jc_loader_state *st = (jc_loader_state *)GC_MALLOC(sizeof(jc_loader_state));
  memset(st, 0, sizeof *st);
  st->obj = obj;
  st->kind = kind;
  st->parent = parent;
  jc_method_area_init(&st->area);
  if (obj != 0) {
    jc_loader_state **slot = loader_state_slot(obj);
    if (slot != NULL) *slot = st;
  }
#ifndef JC_NO_GC
  GC_register_finalizer_no_order(st, loader_state_finalize, NULL, NULL, NULL);
#endif
  return st;
}

static void gate_acquire(int64_t loader, const char *name) {
  jc_loader_state *st = NULL;
  if (loader != 0) {
    loader_lock();
    st = find_state_unlocked(loader);
    if (st == NULL) {
      int64_t parent = loader == g_system_loader ? 0 : system_loader_obj();
      st = new_state_unlocked(loader, JC_LOADER_DEFAULT, parent);
    }
    loader_unlock();
  }
  if (st == NULL) return;
  pthread_mutex_lock(&g_gate_mu);
  load_gate *g = st->gates;
  while (g != NULL) {
    if (g->name == NULL && name == NULL) break;
    if (g->name != NULL && name != NULL && strcmp(g->name, name) == 0) break;
    g = g->next;
  }
  if (g == NULL) {
    g = (load_gate *)GC_MALLOC(sizeof(load_gate));
    memset(g, 0, sizeof *g);
    if (name != NULL) {
      size_t n = strlen(name);
      g->name = (char *)GC_MALLOC(n + 1);
      memcpy(g->name, name, n + 1);
    }
    pthread_cond_init(&g->cv, NULL);
    g->next = st->gates;
    st->gates = g;
  }
  pthread_t self = pthread_self();
  while (g->busy && !pthread_equal(g->owner, self)) pthread_cond_wait(&g->cv, &g_gate_mu);
  if (!g->busy) {
    g->busy = 1;
    g->owner = self;
    g->depth = 1;
  } else {
    g->depth++;
  }
  pthread_mutex_unlock(&g_gate_mu);
}

static void gate_release(int64_t loader, const char *name) {
  if (loader == 0) return;
  loader_lock();
  jc_loader_state *st = find_state_unlocked(loader);
  loader_unlock();
  if (st == NULL) return;
  pthread_mutex_lock(&g_gate_mu);
  for (load_gate *g = st->gates; g != NULL; g = g->next) {
    if (!((name == NULL && g->name == NULL) ||
          (name != NULL && g->name != NULL && strcmp(g->name, name) == 0))) continue;
    if (--g->depth <= 0) {
      g->depth = 0;
      g->busy = 0;
      pthread_cond_broadcast(&g->cv);
    }
    break;
  }
  pthread_mutex_unlock(&g_gate_mu);
}

static char *cl_to_utf8(int64_t s) {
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

static int64_t cl_str(const char *s) {
  return jc_string_from_utf8(s != NULL ? s : "", (int32_t)strlen(s != NULL ? s : ""));
}

static void cl_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static jc_loader_state *find_state(int64_t obj) {
  loader_lock();
  jc_loader_state *st = find_state_unlocked(obj);
  loader_unlock();
  return st;
}

static jc_loader_state *state_for_unlocked(int64_t obj, int32_t create) {
  if (obj == 0) return NULL;
  jc_loader_state *st = find_state_unlocked(obj);
  if (st == NULL && create) {
    int64_t parent = obj == g_system_loader ? 0 : system_loader_obj();
    st = new_state_unlocked(obj, JC_LOADER_DEFAULT, parent);
  }
  return st;
}

/* Loader singletons are published only after their state is installed;
   worker threads (for example the attach listener) call getSystem() while
   the main thread is first initializing class-loader state. */
static int64_t platform_loader_obj(void) {
  loader_lock();
  if (g_platform_loader != 0) {
    int64_t loader = g_platform_loader;
    loader_unlock();
    return loader;
  }
  jc_class *k = jc_class_for_name("java/lang/ClassLoader");
  if (k == NULL) {
    loader_unlock();
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  new_state_unlocked((int64_t)(intptr_t)o, JC_LOADER_PLATFORM, 0);
  g_platform_loader = (int64_t)(intptr_t)o;
  int64_t loader = g_platform_loader;
  loader_unlock();
  return loader;
}

static int64_t system_loader_obj(void) {
  loader_lock();
  if (g_system_loader != 0) {
    int64_t loader = g_system_loader;
    loader_unlock();
    return loader;
  }
  jc_class *k = jc_class_for_name("java/lang/ClassLoader");
  if (k == NULL) {
    loader_unlock();
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t parent = platform_loader_obj();
  new_state_unlocked((int64_t)(intptr_t)o, JC_LOADER_SYSTEM, parent);
  g_system_loader = (int64_t)(intptr_t)o;
  int64_t loader = g_system_loader;
  loader_unlock();
  return loader;
}

static jc_loader_state *state_for(int64_t obj, int32_t create) {
  if (obj == 0) jc_throw_null();
  loader_lock();
  jc_loader_state *st = state_for_unlocked(obj, create);
  loader_unlock();
  return st;
}

jc_loader_state *jc_classloader_state_for(int64_t loader, int create) {
  loader_lock();
  jc_loader_state *st = loader == 0 ? bootstrap_state_unlocked()
                                    : state_for_unlocked(loader, create);
  loader_unlock();
  return st;
}

int64_t jc_classloader_try_load(int64_t loader, int64_t name) {
  if (loader == 0 || name == 0) return 0;
  return jc_try_call2((void *)jc_classloader_v_loadClass, loader, name);
}

int32_t jc_classloader_collect_runtime_classes(jc_class **out, int32_t max) {
  loader_lock();
  int32_t total = 0;
  int32_t n = 0;
  for (jc_meta_entry *e = g_meta_entries; e != NULL; e = e->next) {
    jc_class *k = (jc_class *)e->ptr;
    if (k == NULL || k->kind == JC_KIND_ARRAY) continue;
    total++;
    if (out == NULL || n >= max) continue;
    int32_t dup = 0;
    for (int32_t i = 0; i < n; i++) if (out[i] == k) { dup = 1; break; }
    if (!dup) out[n++] = k;
  }
  loader_unlock();
  if (out == NULL || max <= 0) return total;
  return n;
}

jc_method_area *jc_loader_method_area(jc_loader_state *st) {
  return st != NULL ? &st->area : NULL;
}

int64_t jc_classloader_state_loader(jc_loader_state *st) {
  return st != NULL ? st->obj : 0;
}

void *jc_loader_aux_get(jc_loader_state *st, int slot) {
  if (st == NULL || slot < 0 || slot >= JC_LOADER_AUX_COUNT) return NULL;
  return st->aux[slot];
}

void jc_loader_aux_set(jc_loader_state *st, int slot, void *value) {
  if (st == NULL || slot < 0 || slot >= JC_LOADER_AUX_COUNT) return;
  st->aux[slot] = value;
}

int64_t jc_classloader_getSystem(void) { return system_loader_obj(); }

int64_t jc_classloader_getPlatform(void) { return platform_loader_obj(); }

void jc_classloader_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_security_check_create_classloader();
  jc_loader_state *st = state_for(o, 1);
  st->kind = JC_LOADER_DEFAULT;
  st->parent = system_loader_obj();
  st->name = 0;
}

void jc_classloader_init_parent(int64_t o, int64_t parent) {
  if (o == 0) jc_throw_null();
  jc_security_check_create_classloader();
  jc_loader_state *st = state_for(o, 1);
  st->kind = JC_LOADER_DEFAULT;
  st->parent = parent;
  st->name = 0;
}

void jc_classloader_init_name(int64_t o, int64_t name, int64_t parent) {
  jc_classloader_init_parent(o, parent);
  if (o != 0) {
    jc_loader_state *st = state_for(o, 1);
    st->name = name;
  }
}

int64_t jc_classloader_getParent(int64_t o) {
  jc_loader_state *st = state_for(o, 1);
  return st->parent;
}

static void urlclass_init_impl(int64_t o, int64_t urls, int64_t parent, int32_t has_parent) {
  if (o == 0) jc_throw_null();
  jc_security_check_create_classloader();
  jc_loader_state *st = state_for(o, 1);
  st->kind = JC_LOADER_URL;
  st->urls = urls;
  st->parent = has_parent ? parent : system_loader_obj();
  st->closed = 0;
}

void jc_urlclassloader_init(int64_t o, int64_t urls) {
  urlclass_init_impl(o, urls, 0, 0);
}

void jc_urlclassloader_init_parent(int64_t o, int64_t urls, int64_t parent) {
  urlclass_init_impl(o, urls, parent, 1);
}

void jc_urlclassloader_init_factory(int64_t o, int64_t urls, int64_t parent, int64_t factory) {
  (void)factory;
  urlclass_init_impl(o, urls, parent, 1);
}

void jc_urlclassloader_init_name(int64_t o, int64_t name, int64_t urls, int64_t parent) {
  urlclass_init_impl(o, urls, parent, 1);
  jc_loader_state *st = state_for(o, 1);
  st->name = name;
}

void jc_urlclassloader_init_name_factory(int64_t o, int64_t name, int64_t urls,
                                         int64_t parent, int64_t factory) {
  (void)factory;
  urlclass_init_impl(o, urls, parent, 1);
  jc_loader_state *st = state_for(o, 1);
  st->name = name;
}

static int64_t new_urlclassloader(int64_t urls, int64_t parent, int32_t has_parent) {
  jc_class *k = jc_class_for_name("java/net/URLClassLoader");
  if (k == NULL) {
    cl_throw("java/lang/UnsupportedOperationException", "URLClassLoader is not available");
    return 0;
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  urlclass_init_impl(obj, urls, parent, has_parent);
  return obj;
}

int64_t jc_urlclassloader_newInstance(int64_t urls) {
  return new_urlclassloader(urls, 0, 0);
}

int64_t jc_urlclassloader_newInstance_parent(int64_t urls, int64_t parent) {
  return new_urlclassloader(urls, parent, 1);
}

int64_t jc_urlclassloader_getURLs(int64_t o) {
  jc_loader_state *st = state_for(o, 1);
  jc_class *arrk = jc_class_for_name("[Ljava/net/URL;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  if (arrk == NULL) return 0;
  int32_t n = 0;
  jc_array *src = st->urls != 0 ? (jc_array *)(intptr_t)st->urls : NULL;
  if (src != NULL && src->length > 0) n = src->length;
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  if (src != NULL && n > 0) memcpy(a->data, src->data, (size_t)n * 8);
  return (int64_t)(intptr_t)a;
}

void jc_urlclassloader_close(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_loader_state *st = state_for(o, 1);
  st->closed = 1;
}

/* --------------------------------------------- per-class runtime metadata */

jc_class_meta *jc_class_meta_for(jc_class *cls, int create) {
  if (cls == NULL) return NULL;
  if (cls->meta != NULL) return cls->meta;
  if (!create) return NULL;
  loader_lock();
  jc_class_meta *m = cls->meta;
  if (m == NULL) {
    m = (jc_class_meta *)GC_MALLOC(sizeof(jc_class_meta));
    memset(m, 0, sizeof *m);
    m->cls = cls;
    m->cp_source = cls->cp;
    jc_loader_state *owner = bootstrap_state_unlocked();
    m->owner = owner;
    m->next = owner->classes;
    owner->classes = m;
    cls->meta = m;
    jc_method_area_track(m, JC_MA_CLASS_META, m, sizeof(jc_class_meta));
  }
  loader_unlock();
  return m;
}


void jc_class_set_effective_loader(jc_class *k, int64_t loader) {
  if (k == NULL) return;
  jc_class_ptr_register(k);
  jc_class_meta *m = k->meta;
  if (m == NULL || m->cls != k) {
    /* Standalone runtime class (e.g. generated proxy); do not alias the
       metadata of the compiled template class. */
    m = (jc_class_meta *)GC_MALLOC(sizeof(jc_class_meta));
    memset(m, 0, sizeof *m);
    m->cls = k;
    k->meta = m;
  }
  if (m->runtime_class) {
    loader_lock();
    m->loader = loader;
    loader_unlock();
    return;
  }
  jc_class_register_runtime(k, loader);
}

int64_t jc_classloader_system_loader(void) { return system_loader_obj(); }

int32_t jc_classloader_visible(int64_t loader, jc_class *k) {
  if (k == NULL) return 0;
  int64_t kl = jc_class_get_classloader((int64_t)(intptr_t)k);
  if (kl == loader) return 1;
  if (kl == 0 && k->name != NULL &&
      (strncmp(k->name, "java/", 5) == 0 || strncmp(k->name, "javax/", 6) == 0 ||
       strncmp(k->name, "jdk/", 4) == 0 || strncmp(k->name, "sun/", 4) == 0 ||
       strncmp(k->name, "com/sun/", 8) == 0)) {
    return 1;
  }
  if (loader == 0) {
    return kl == 0;
  }
  for (int64_t l = loader; l != 0; ) {
    if (kl == l) return 1;
    jc_loader_state *st = find_state(l);
    if (st == NULL) break;
    if (st->kind == JC_LOADER_SYSTEM && kl == system_loader_obj()) return 1;
    if (st->kind == JC_LOADER_PLATFORM && kl == platform_loader_obj()) return 1;
    if (st->parent == l) break;
    l = st->parent;
  }
  return 0;
}

jc_class *jc_class_canonical(jc_class *k) {
  if (k == NULL) return NULL;
  jc_class_meta *m = k->meta;
  return (m != NULL && m->canonical != NULL) ? m->canonical : k;
}

int64_t jc_class_effective_loader(jc_class *k) {
  if (k == NULL) return 0;
  jc_class_meta *m = k->meta;
  return (m != NULL && m->runtime_class) ? m->loader : 0;
}

int32_t jc_is_runtime_class_ptr(int64_t p) {
  if (p == 0) return 0;
  return meta_registry_has((void *)(intptr_t)p);
}

static int32_t is_primitive_class(jc_class *k) {
  if (k == NULL || k->name == NULL) return 0;
  const char *n = k->name;
  return strcmp(n, "int") == 0 || strcmp(n, "long") == 0 || strcmp(n, "short") == 0 ||
         strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 || strcmp(n, "boolean") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0 || strcmp(n, "void") == 0;
}

static int32_t is_bootstrap_class(jc_class *k) {
  if (k == NULL) return 0;
  if (k->kind == JC_KIND_PRIMITIVE || is_primitive_class(k)) return 1;
  if (k->kind == JC_KIND_ARRAY) {
    if (k->component == NULL) return 1;
    return is_bootstrap_class(k->component);
  }
  if (k->class_hash != 0) return 0;
  const char *n = k->name != NULL ? k->name : "";
  return strncmp(n, "java/", 5) == 0 || strncmp(n, "javax/", 6) == 0 ||
         strncmp(n, "jdk/", 4) == 0 || strncmp(n, "sun/", 4) == 0 ||
         strncmp(n, "com/sun/", 8) == 0;
}

int64_t jc_class_get_classloader(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY && k->component != NULL)
    return jc_class_get_classloader((int64_t)(intptr_t)k->component);
  jc_class_meta *m = k->meta;
  if (m != NULL && m->runtime_class) return m->loader;
  if (is_bootstrap_class(k)) return 0;
  return system_loader_obj();
}

void jc_class_register_runtime(jc_class *cls, int64_t loader) {
  if (cls == NULL) return;
  jc_class_ptr_register(cls);
  loader_lock();
  jc_loader_state *owner = loader == 0 ? bootstrap_state_unlocked()
                                       : state_for_unlocked(loader, 1);
  jc_class_meta *meta = cls->meta;
  if (meta == NULL) {
    meta = (jc_class_meta *)GC_MALLOC(sizeof(jc_class_meta));
    memset(meta, 0, sizeof *meta);
    meta->cls = cls;
    cls->meta = meta;
  }
  if (!meta->runtime_class) {
    meta->owner = owner;
    meta->loader = loader;
    meta->cp_source = cls->cp;
    meta->runtime_class = 1;
    meta->next = owner->classes;
    owner->classes = meta;
    meta_registry_add_locked(cls, owner);
    jc_method_area_track(meta, JC_MA_CLASS, cls, sizeof(jc_class));
    jc_method_area_track(meta, JC_MA_CLASS_META, meta, sizeof(jc_class_meta));
    g_runtime_loaded++;
    g_runtime_total++;
  }
  loader_unlock();
}

jc_class *jc_class_lookup_runtime(int64_t loader, const char *name) {
  if (name == NULL) return NULL;
  loader_lock();
  jc_loader_state *st = loader == 0 ? bootstrap_state_unlocked()
                                    : find_state_unlocked(loader);
  jc_class *found = NULL;
  if (st != NULL) {
    for (jc_class_meta *m = st->classes; m != NULL; m = m->next) {
      if (m->runtime_class && m->cls != NULL && m->cls->kind == JC_KIND_ARRAY &&
          m->cls->name != NULL && strcmp(m->cls->name, name) == 0) {
        found = m->cls;
        break;
      }
    }
  }
  loader_unlock();
  return found;
}

int32_t jc_classloader_runtime_loaded_count(void) {
  loader_lock();
  int32_t n = (int32_t)g_runtime_loaded;
  loader_unlock();
  return n;
}

int64_t jc_classloader_total_loaded_count(void) {
  loader_lock();
  int64_t n = g_runtime_total;
  loader_unlock();
  return n;
}

int64_t jc_classloader_unloaded_count(void) {
  loader_lock();
  int64_t n = g_runtime_unloaded;
  loader_unlock();
  return n;
}

static jc_class *loader_find_loaded(int64_t loader, const char *name) {
  loader_lock();
  jc_loader_state *st = find_state_unlocked(loader);
  if (st == NULL) {
    loader_unlock();
    return NULL;
  }
  for (jc_loaded_entry *e = st->loaded; e != NULL; e = e->next) {
    if (e->klass != NULL && e->klass->name != NULL && strcmp(e->klass->name, name) == 0) {
      jc_class *found = e->klass;
      loader_unlock();
      return found;
    }
  }
  loader_unlock();
  return NULL;
}

static int32_t hierarchy_has_conflict(jc_class *cls, jc_class *other) {
  if (cls == NULL || other == NULL) return 0;
  if (cls->kind  == JC_KIND_ARRAY || cls->kind == JC_KIND_PRIMITIVE) return 0;
  if (cls->name != NULL && other->name != NULL &&
      strcmp(cls->name, other->name) == 0 && cls != other) return 1;
  for (int32_t i = 0; i < cls->iface_count; i++) {
    if (cls->ifaces[i].iface != NULL &&
        hierarchy_has_conflict(cls->ifaces[i].iface, other)) return 1;
  }
  return hierarchy_has_conflict(cls->super, other);
}

static int32_t class_conflicts_with_loaded(jc_class *a, jc_class *b) {
  if (a == NULL || b == NULL) return 0;
  if (a == b) return 0;
  if (a->kind == JC_KIND_ARRAY || a->kind == JC_KIND_PRIMITIVE) return 0;
  if (b->kind == JC_KIND_ARRAY || b->kind == JC_KIND_PRIMITIVE) return 0;
  if (hierarchy_has_conflict(a, b)) return 1;
  if (hierarchy_has_conflict(b, a)) return 1;
  return 0;
}

static void loader_record_loaded(int64_t loader, jc_class *k) {
  if (loader == 0 || k == NULL) return;
  loader_lock();
  jc_loader_state *st = state_for_unlocked(loader, 1);
  if (st == NULL) {
    loader_unlock();
    return;
  }
  for (jc_loaded_entry *e = st->loaded; e != NULL; e = e->next) {
    if (e->klass == k) {
      loader_unlock();
      return;
    }
    if (class_conflicts_with_loaded(k, e->klass)) {
      char msg[768];
      snprintf(msg, sizeof msg,
               "loader constraint violation: loader wants to load class %s. "
               "A different class with the same name was previously loaded.",
               k->name != NULL ? k->name : "?");
      loader_unlock();
      cl_throw("java/lang/LinkageError", msg);
      return;
    }
  }
  jc_loaded_entry *e = (jc_loaded_entry *)GC_MALLOC(sizeof(jc_loaded_entry));
  e->klass = k;
  e->next = st->loaded;
  st->loaded = e;
  loader_unlock();
}

/* -------------------------------------------------- loader context/statics */

int32_t jc_classloader_registerAsParallelCapable(jc_class *cls) {
  if (cls == NULL) return 0;
  if (strcmp(cls->name, "java/lang/ClassLoader") == 0) return 0;
  int32_t isSub = 0;
  for (jc_class *c = cls; c != NULL; c = c->super) {
    if (strcmp(c->name, "java/lang/ClassLoader") == 0) {
      isSub = 1;
      break;
    }
  }
  if (!isSub) return 0;
  cls->flags |= 4;
  jc_class *active = jc_class_resolve_active(cls);
  if (active != NULL) active->flags |= 4;
  return 1;
}

int32_t jc_classloader_isParallelCapable(int64_t loader) {
  if (loader == 0) return 0;
  jc_class *k = jc_class_of(loader);
  if (k == NULL) return 0;
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->flags & 4) return 1;
  }
  jc_class *canon = jc_class_canonical(k);
  return canon != NULL && (canon->flags & 4) ? 1 : 0;
}

void jc_register_static_init(jc_class *cls, void *addr, int64_t value) {
  (void)cls;
  if (addr == NULL) return;
  for (jc_static_init_entry *e = g_static_inits; e != NULL; e = e->next) {
    if (e->addr == addr) {
      e->value = value;
      e->is_ref = 0;
      return;
    }
  }
  jc_static_init_entry *e = (jc_static_init_entry *)GC_MALLOC(sizeof(jc_static_init_entry));
  e->addr = addr;
  e->value = value;
  e->is_ref = 0;
  e->next = g_static_inits;
  g_static_inits = e;
}

void jc_register_static_init_ref(jc_class *cls, void *addr, int64_t value) {
  (void)cls;
  if (addr == NULL) return;
  for (jc_static_init_entry *e = g_static_inits; e != NULL; e = e->next) {
    if (e->addr == addr) {
      e->value = value;
      e->is_ref = 1;
      return;
    }
  }
  jc_static_init_entry *e = (jc_static_init_entry *)GC_MALLOC(sizeof(jc_static_init_entry));
  e->addr = addr;
  e->value = value;
  e->is_ref = 1;
  e->next = g_static_inits;
  g_static_inits = e;
}

static int64_t static_init_for(void *addr) {
  for (jc_static_init_entry *e = g_static_inits; e != NULL; e = e->next) {
    if (e->addr == addr) return e->value;
  }
  return 0;
}

static jc_static_slot *static_slot_for(jc_class_meta *meta, void *addr, int32_t create,
                                       int32_t is_ref) {
  if (meta == NULL || addr == NULL) return NULL;
  for (jc_static_slot *s = (jc_static_slot *)meta->statics; s != NULL; s = s->next) {
    if (s->addr == addr) return s;
  }
  if (!create) return NULL;
  jc_static_slot *s = (jc_static_slot *)GC_MALLOC(sizeof(jc_static_slot));
  s->addr = addr;
  int64_t init = static_init_for(addr);
  s->is_ref = is_ref ? 1 : 0;
  s->value = (is_ref && init != 0) ? jc_ref_compress(init) : init;
  s->next = (jc_static_slot *)meta->statics;
  meta->statics = s;
  return s;
}

static int64_t static_get_in_mode(jc_class *cls, void *addr, int32_t ordered) {
  if (addr == NULL) return 0;
  jc_class_meta *meta = cls != NULL ? cls->meta : NULL;
  if (meta == NULL || meta->canonical == NULL) {
    if (ordered) return __atomic_load_n((int64_t *)addr, __ATOMIC_SEQ_CST);
    return *(int64_t *)addr;
  }
  loader_lock();
  jc_static_slot *s = static_slot_for(meta, addr, 1, 0);
  int64_t value = 0;
  if (s != NULL) {
    value = ordered ? __atomic_load_n(&s->value, __ATOMIC_SEQ_CST) : s->value;
  }
  loader_unlock();
  return value;
}

static void static_put_in_mode(jc_class *cls, void *addr, int64_t value, int32_t ordered) {
  if (addr == NULL) return;
  jc_class_meta *meta = cls != NULL ? cls->meta : NULL;
  if (meta == NULL || meta->canonical == NULL) {
    if (ordered) __atomic_store_n((int64_t *)addr, value, __ATOMIC_SEQ_CST);
    else *(int64_t *)addr = value;
    return;
  }
  loader_lock();
  jc_static_slot *s = static_slot_for(meta, addr, 1, 0);
  if (s != NULL) {
    if (ordered) __atomic_store_n(&s->value, value, __ATOMIC_SEQ_CST);
    else s->value = value;
  }
  loader_unlock();
}

static int64_t static_get_in_ref_mode(jc_class *cls, void *addr, int32_t ordered) {
  if (addr == NULL) return 0;
  jc_class_meta *meta = cls != NULL ? cls->meta : NULL;
  if (meta == NULL || meta->canonical == NULL) {
    return jc_ref_slot_get((const int64_t *)addr, ordered);
  }
  loader_lock();
  jc_static_slot *s = static_slot_for(meta, addr, 1, 1);
  int64_t value = 0;
  if (s != NULL) {
    value = ordered ? __atomic_load_n(&s->value, __ATOMIC_SEQ_CST) : s->value;
  }
  loader_unlock();
  return jc_ref_decompress(value);
}

static void static_put_in_ref_mode(jc_class *cls, void *addr, int64_t value, int32_t ordered) {
  if (addr == NULL) return;
  jc_class_meta *meta = cls != NULL ? cls->meta : NULL;
  if (meta == NULL || meta->canonical == NULL) {
    jc_ref_slot_set((int64_t *)addr, value, ordered);
    return;
  }
  loader_lock();
  jc_static_slot *s = static_slot_for(meta, addr, 1, 1);
  int64_t old = 0;
  if (s != NULL) {
    int64_t ref = jc_ref_compress(value);
    if (ordered) old = __atomic_exchange_n(&s->value, ref, __ATOMIC_SEQ_CST);
    else {
      old = s->value;
      s->value = ref;
    }
  }
  loader_unlock();
  jc_ref_release(old);
}

int64_t jc_static_get_in(jc_class *cls, void *addr) {
  return static_get_in_mode(cls, addr, 0);
}

void jc_static_put_in(jc_class *cls, void *addr, int64_t value) {
  static_put_in_mode(cls, addr, value, 0);
}

int64_t jc_static_get_in_ordered(jc_class *cls, void *addr) {
  return static_get_in_mode(cls, addr, 1);
}

void jc_static_put_in_ordered(jc_class *cls, void *addr, int64_t value) {
  static_put_in_mode(cls, addr, value, 1);
}

int64_t *jc_static_slot_ptr(jc_class *cls, void *addr) {
  if (addr == NULL) return NULL;
  jc_class_meta *meta = cls != NULL ? cls->meta : NULL;
  if (meta == NULL || meta->canonical == NULL) return (int64_t *)addr;
  loader_lock();
  jc_static_slot *s = static_slot_for(meta, addr, 1, 0);
  int64_t *out = s != NULL ? &s->value : (int64_t *)addr;
  loader_unlock();
  return out;
}

int64_t *jc_static_ref_slot_ptr(jc_class *cls, void *addr) {
  if (addr == NULL) return NULL;
  jc_class_meta *meta = cls != NULL ? cls->meta : NULL;
  if (meta == NULL || meta->canonical == NULL) return (int64_t *)addr;
  loader_lock();
  jc_static_slot *s = static_slot_for(meta, addr, 1, 1);
  int64_t *out = s != NULL ? &s->value : (int64_t *)addr;
  loader_unlock();
  return out;
}

int64_t jc_static_get_in_ref(jc_class *cls, void *addr) {
  return static_get_in_ref_mode(cls, addr, 0);
}

void jc_static_put_in_ref(jc_class *cls, void *addr, int64_t value) {
  static_put_in_ref_mode(cls, addr, value, 0);
}

int64_t jc_static_get_in_ref_ordered(jc_class *cls, void *addr) {
  return static_get_in_ref_mode(cls, addr, 1);
}

void jc_static_put_in_ref_ordered(jc_class *cls, void *addr, int64_t value) {
  static_put_in_ref_mode(cls, addr, value, 1);
}

static int32_t name_is_bootstrap(const char *n);

static jc_class *resolve_loaded_under(jc_class *canonical, int64_t loader) {
  if (canonical == NULL || loader == 0) return canonical;
  const char *name = canonical->name;
  int32_t has_system_parent = 0;
  for (int64_t l = loader; l != 0; ) {
    jc_class *k = loader_find_loaded(l, name);
    if (k != NULL) return k;
    jc_loader_state *st = find_state(l);
    if (st == NULL) break;
    if (st->kind == JC_LOADER_SYSTEM || st->kind == JC_LOADER_PLATFORM) has_system_parent = 1;
    l = st->parent;
  }
  if (!has_system_parent && !name_is_bootstrap(name)) {
    int64_t r = jc_try_call2((void *)jc_classloader_v_loadClass, loader, cl_str(name));
    if (r != 0) {
      jc_class *k = (jc_class *)(intptr_t)r;
      if (k->name != NULL && strcmp(k->name, name) == 0) return k;
    }
  }
  return canonical;
}

static void check_constraint_type(jc_class *canon, int64_t loader, int64_t target_loader) {
  if (canon == NULL || name_is_bootstrap(canon->name)) return;
  jc_class *under_caller = resolve_loaded_under(canon, loader);
  jc_class *under_target = resolve_loaded_under(canon, target_loader);
  if (under_caller != under_target) {
    char msg[512];
    snprintf(msg, sizeof msg,
             "loader constraint violation: different Class objects for the type %s used in the signature",
             canon->name);
    cl_throw("java/lang/LinkageError", msg);
  }
}

void jc_check_loader_constraint(jc_class *caller, jc_class *target, const char *desc) {
  (void)caller;
  int64_t loader = g_active_loader;
  if (loader == 0 || target == NULL || desc == NULL) return;
  /* Fast path: a runtime class already defined by the active loader resolves
     to itself on the common per-loader path. */
  jc_class_meta *tm = target->meta;
  if (tm != NULL && tm->runtime_class && tm->loader == loader) return;
  jc_class *resolved_target = resolve_loaded_under(target, loader);
  int64_t target_loader = jc_class_effective_loader(resolved_target);
  if (target_loader == loader) return;
  char name[512];
  const char *p = desc;
  if (*p == '(') {
    p++;
    while (*p && *p != ')') {
      const char *start = p;
      if (*p == '[') while (*p == '[') p++;
      if (*p == 'L') {
        p++;
        size_t n = 0;
        while (*p && *p != ';') {
          if (n + 1 < sizeof name) name[n++] = *p;
          p++;
        }
        name[n] = 0;
        if (*p == ';') p++;
        if (n > 0) check_constraint_type(jc_class_for_name(name), loader, target_loader);
      } else if (*p) {
        p++;
      }
      if (p == start) break;
    }
    if (*p == ')') p++;
  }
  if (*p) {
    while (*p == '[') p++;
    if (*p == 'L') {
      p++;
      size_t n = 0;
      while (*p && *p != ';') {
        if (n + 1 < sizeof name) name[n++] = *p;
        p++;
      }
      name[n] = 0;
      if (n > 0) check_constraint_type(jc_class_for_name(name), loader, target_loader);
    }
  }
}

jc_class *jc_class_resolve_active(jc_class *k) {
  if (k == NULL) return NULL;
  jc_class_meta *m = k->meta;
  if (m != NULL && m->runtime_class) return k;
  return resolve_loaded_under(k, g_active_loader);
}

int64_t jc_class_set_active(jc_class *k) {
  int64_t prev = g_active_loader;
  g_active_loader = jc_class_effective_loader(k);
  return prev;
}

int64_t jc_method_enter(jc_class *canonical, int64_t self) {
  int64_t prev = g_active_loader;
  if (self != 0) {
    jc_class *sk = jc_class_of(self);
    if (sk != NULL) g_active_loader = jc_class_effective_loader(sk);
  } else if (canonical != NULL) {
    jc_class *resolved = resolve_loaded_under(canonical, prev);
    g_active_loader = jc_class_effective_loader(resolved);
  }
  return prev;
}

void jc_method_reenter(jc_class *canonical, int64_t self, int64_t prev) {
  if (self != 0) {
    jc_class *sk = jc_class_of(self);
    g_active_loader = sk != NULL ? jc_class_effective_loader(sk) : prev;
  } else if (canonical != NULL) {
    jc_class *resolved = resolve_loaded_under(canonical, prev);
    g_active_loader = jc_class_effective_loader(resolved);
  } else {
    g_active_loader = prev;
  }
}

void jc_method_leave(int64_t prev) { g_active_loader = prev; }

static int64_t static_get_mode(jc_class *canonical, int64_t self, void *addr,
                              int32_t ordered) {
  int64_t loader = g_active_loader;
  if (self != 0) {
    jc_class *sk = jc_class_of(self);
    if (sk != NULL) loader = jc_class_effective_loader(sk);
  }
  jc_class *resolved = resolve_loaded_under(canonical, loader);
  if (resolved == canonical) {
    if (ordered) return __atomic_load_n((int64_t *)addr, __ATOMIC_SEQ_CST);
    return *(int64_t *)addr;
  }
  return static_get_in_mode(resolved, addr, ordered);
}

static void static_put_mode(jc_class *canonical, int64_t self, void *addr,
                            int64_t value, int32_t ordered) {
  int64_t loader = g_active_loader;
  if (self != 0) {
    jc_class *sk = jc_class_of(self);
    if (sk != NULL) loader = jc_class_effective_loader(sk);
  }
  jc_class *resolved = resolve_loaded_under(canonical, loader);
  if (resolved == canonical) {
    if (ordered) __atomic_store_n((int64_t *)addr, value, __ATOMIC_SEQ_CST);
    else *(int64_t *)addr = value;
    return;
  }
  static_put_in_mode(resolved, addr, value, ordered);
}

int64_t jc_static_get(jc_class *canonical, int64_t self, void *addr) {
  return static_get_mode(canonical, self, addr, 0);
}

void jc_static_put(jc_class *canonical, int64_t self, void *addr, int64_t value) {
  static_put_mode(canonical, self, addr, value, 0);
}

int64_t jc_static_get_ordered(jc_class *canonical, int64_t self, void *addr) {
  return static_get_mode(canonical, self, addr, 1);
}

void jc_static_put_ordered(jc_class *canonical, int64_t self, void *addr,
                           int64_t value) {
  static_put_mode(canonical, self, addr, value, 1);
}

static int64_t static_get_ref_mode(jc_class *canonical, int64_t self, void *addr,
                                   int32_t ordered) {
  int64_t loader = g_active_loader;
  if (self != 0) {
    jc_class *sk = jc_class_of(self);
    if (sk != NULL) loader = jc_class_effective_loader(sk);
  }
  jc_class *resolved = resolve_loaded_under(canonical, loader);
  if (resolved == canonical) return jc_ref_slot_get((const int64_t *)addr, ordered);
  return static_get_in_ref_mode(resolved, addr, ordered);
}

static void static_put_ref_mode(jc_class *canonical, int64_t self, void *addr,
                                int64_t value, int32_t ordered) {
  int64_t loader = g_active_loader;
  if (self != 0) {
    jc_class *sk = jc_class_of(self);
    if (sk != NULL) loader = jc_class_effective_loader(sk);
  }
  jc_class *resolved = resolve_loaded_under(canonical, loader);
  if (resolved == canonical) {
    jc_ref_slot_set((int64_t *)addr, value, ordered);
    return;
  }
  static_put_in_ref_mode(resolved, addr, value, ordered);
}

int64_t jc_static_get_ref(jc_class *canonical, int64_t self, void *addr) {
  return static_get_ref_mode(canonical, self, addr, 0);
}

void jc_static_put_ref(jc_class *canonical, int64_t self, void *addr, int64_t value) {
  static_put_ref_mode(canonical, self, addr, value, 0);
}

int64_t jc_static_get_ref_ordered(jc_class *canonical, int64_t self, void *addr) {
  return static_get_ref_mode(canonical, self, addr, 1);
}

void jc_static_put_ref_ordered(jc_class *canonical, int64_t self, void *addr,
                               int64_t value) {
  static_put_ref_mode(canonical, self, addr, value, 1);
}

static char *normalize_class_name(const char *s) {
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) out[i] = s[i] == '.' ? '/' : s[i];
  out[n] = '\0';
  return out;
}

/* ------------------------------------------------------ override calls */

static void *find_override(int64_t loader, const char *name, const char *desc) {
  if (loader == 0) return NULL;
  jc_class *k = jc_class_of(loader);
  if (k == NULL) return NULL;
  return jc_reflect_method_fn(k, name, desc);
}

static int64_t call_fn2(void *fn, int64_t a, int64_t b) {
  return ((int64_t (*)(int64_t, int64_t))fn)(a, b);
}

static int64_t call_fn3(void *fn, int64_t a, int64_t b, int64_t c) {
  return ((int64_t (*)(int64_t, int64_t, int64_t))fn)(a, b, c);
}

int64_t jc_classloader_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_loader_state *st = state_for(o, 1);
  if (st == NULL) return 0;
  if (st->kind == JC_LOADER_SYSTEM) return cl_str("app");
  if (st->kind == JC_LOADER_PLATFORM) return cl_str("platform");
  return st->name;
}

int64_t jc_classloader_v_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  void *ov = find_override(o, "getName", "()Ljava/lang/String;");
  if (ov != NULL) return ((int64_t (*)(int64_t))ov)(o);
  return jc_classloader_getName(o);
}

/* --------------------------------------------------------- URL helpers */

static int32_t path_is_dir(const char *path) {
  struct stat st;
  if (path == NULL || stat(path, &st) != 0) return 0;
  return S_ISDIR(st.st_mode) ? 1 : 0;
}

static int32_t path_is_file(const char *path) {
  struct stat st;
  if (path == NULL || stat(path, &st) != 0) return 0;
  return S_ISREG(st.st_mode) ? 1 : 0;
}

static int64_t new_url_from_spec(const char *spec) {
  if (spec == NULL || spec[0] == '\0') return 0;
  jc_class *k = jc_class_for_name("java/net/URL");
  if (k == NULL) return 0;
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  jc_url_init(obj, cl_str(spec));
  return obj;
}

static int64_t url_to_utf8_str(int64_t url) {
  if (url == 0) return 0;
  return jc_url_toString(url);
}

/* Extract a local filesystem path from a file: or jar:file: URL object. */
static char *url_local_path(int64_t url, int32_t *is_jar) {
  *is_jar = 0;
  if (url == 0) return NULL;
  int64_t protoStr = jc_url_getProtocol(url);
  char *proto = cl_to_utf8(protoStr);
  if (proto != NULL && strcmp(proto, "file") == 0) {
    char *path = cl_to_utf8(jc_url_getPath(url));
    if (path == NULL) return NULL;
    if (path_is_dir(path)) {
      *is_jar = 0;
      return path;
    }
    *is_jar = 1;
    return path;
  }
  if (proto != NULL && strcmp(proto, "jar") == 0) {
    char *spec = cl_to_utf8(jc_url_toString(url));
    if (spec == NULL) return NULL;
    const char *p = spec;
    if (strncmp(p, "jar:", 4) == 0) p += 4;
    if (strncmp(p, "file:", 5) == 0) p += 5;
    if (p[0] == '/' && p[1] == '/') p += 2;
    const char *bang = strstr(p, "!/");
    if (bang == NULL) return NULL;
    size_t n = (size_t)(bang - p);
    char *path = (char *)GC_MALLOC(n + 1);
    memcpy(path, p, n);
    path[n] = '\0';
    *is_jar = 1;
    return path;
  }
  return NULL;
}

static int64_t read_file_bytes_obj(const char *path, int32_t *outLen) {
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) {
    *outLen = 0;
    return 0;
  }
  long size = -1;
  if (fseek(f, 0, SEEK_END) == 0) {
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
  }
  if (size < 0) {
    fclose(f);
    *outLen = 0;
    return 0;
  }
  jc_class *arrk = jc_class_for_name("[B");
  if (arrk == NULL) {
    fclose(f);
    *outLen = 0;
    return 0;
  }
  jc_array *a = (jc_array *)jc_newarray(arrk, (int32_t)size, 1);
  size_t got = size > 0 ? fread(a->data, 1, (size_t)size, f) : 0;
  fclose(f);
  if ((long)got != size) {
    *outLen = 0;
    return 0;
  }
  *outLen = (int32_t)size;
  return (int64_t)(intptr_t)a;
}

static int32_t url_path_exists(int64_t url, const char *entry) {
  int32_t isJar = 0;
  char *path = url_local_path(url, &isJar);
  if (path == NULL) return 0;
  if (!isJar) {
    size_t n = strlen(path) + strlen(entry) + 2;
    char *full = (char *)GC_MALLOC(n);
    if (path[0] != '\0' && path[strlen(path) - 1] == '/')
      snprintf(full, n, "%s%s", path, entry);
    else
      snprintf(full, n, "%s/%s", path, entry);
    return path_is_file(full);
  }
  if (!path_is_file(path)) return 0;
  int64_t bytes = jc_zip_read_entry_bytes(cl_str(path), cl_str(entry));
  return bytes != 0;
}

static int64_t url_find_resource(int64_t urls, const char *name) {
  if (urls == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)urls;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t url = *(int64_t *)(a->data + (size_t)i * 8);
    if (url == 0) continue;
    int32_t isJar = 0;
    char *path = url_local_path(url, &isJar);
    if (path == NULL) continue;
    if (isJar) {
      if (!path_is_file(path)) continue;
      int64_t bytes = jc_zip_read_entry_bytes(cl_str(path), cl_str(name));
      if (bytes == 0) continue;
      char *spec = cl_to_utf8(url_to_utf8_str(url));
      size_t cap = strlen(spec) + strlen(name) + 12;
      char *out = (char *)GC_MALLOC(cap);
      /* Use file: base for canonical jar URL; fall back to original spec. */
      if (strncmp(spec, "file:", 5) == 0) {
        snprintf(out, cap, "jar:%s!/%s", spec, name);
      } else if (strncmp(spec, "jar:", 4) == 0) {
        char *base = (char *)GC_MALLOC(strlen(spec) + strlen(name) + 8);
        if (strstr(spec, "!/") != NULL) {
          snprintf(base, strlen(spec) + strlen(name) + 8, "%s%s", spec, name);
        } else {
          snprintf(base, strlen(spec) + strlen(name) + 8, "%s!/%s", spec, name);
        }
        out = base;
      } else {
        snprintf(out, cap, "jar:file:%s!/%s", path, name);
      }
      return new_url_from_spec(out);
    }
    size_t cap = strlen(path) + strlen(name) + 8;
    char *full = (char *)GC_MALLOC(cap);
    if (path[0] != '\0' && path[strlen(path) - 1] == '/')
      snprintf(full, cap, "%s%s", path, name);
    else
      snprintf(full, cap, "%s/%s", path, name);
    if (!path_is_file(full)) continue;
    char *spec = (char *)GC_MALLOC(strlen(full) + 8);
    if (full[0] == '/')
      snprintf(spec, strlen(full) + 8, "file:%s", full);
    else
      snprintf(spec, strlen(full) + 8, "file:///%s", full);
    return new_url_from_spec(spec);
  }
  return 0;
}

static int64_t url_find_all_resources(int64_t urls, const char *name, int64_t list) {
  if (urls == 0) return list;
  jc_array *a = (jc_array *)(intptr_t)urls;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t url = *(int64_t *)(a->data + (size_t)i * 8);
    if (url == 0) continue;
    int32_t isJar = 0;
    char *path = url_local_path(url, &isJar);
    if (path == NULL) continue;
    if (isJar) {
      if (!path_is_file(path)) continue;
      int64_t bytes = jc_zip_read_entry_bytes(cl_str(path), cl_str(name));
      if (bytes == 0) continue;
      char *spec = cl_to_utf8(url_to_utf8_str(url));
      size_t cap = strlen(spec) + strlen(name) + 16;
      char *out = (char *)GC_MALLOC(cap);
      if (strncmp(spec, "file:", 5) == 0)
        snprintf(out, cap, "jar:%s!/%s", spec, name);
      else
        snprintf(out, cap, "jar:file:%s!/%s", path, name);
      int64_t u = new_url_from_spec(out);
      if (u != 0) jc_list_add(list, u);
      continue;
    }
    size_t cap = strlen(path) + strlen(name) + 8;
    char *full = (char *)GC_MALLOC(cap);
    if (path[0] != '\0' && path[strlen(path) - 1] == '/')
      snprintf(full, cap, "%s%s", path, name);
    else
      snprintf(full, cap, "%s/%s", path, name);
    if (!path_is_file(full)) continue;
    char *spec = (char *)GC_MALLOC(strlen(full) + 8);
    if (full[0] == '/')
      snprintf(spec, strlen(full) + 8, "file:%s", full);
    else
      snprintf(spec, strlen(full) + 8, "file:///%s", full);
    int64_t u = new_url_from_spec(spec);
    if (u != 0) jc_list_add(list, u);
  }
  return list;
}

static int64_t raw_path_find_class(int64_t loader, int64_t nameStr, const char *internal) {
  jc_loader_state *st = state_for(loader, 0);
  if (st == NULL || st->raw_path_count == 0) return 0;
  size_t entryLen = strlen(internal) + 7;
  char *entry = (char *)GC_MALLOC(entryLen);
  snprintf(entry, entryLen, "%s.class", internal);
  for (int32_t i = 0; i < st->raw_path_count; i++) {
    const char *path = st->raw_paths[i];
    if (path == NULL) continue;
    int32_t len = 0;
    int64_t bytes = 0;
    size_t plen = strlen(path);
    int is_jar = plen > 4 && strcmp(path + plen - 4, ".jar") == 0;
    if (is_jar) {
      if (!path_is_file(path)) continue;
      bytes = jc_zip_read_entry_bytes(cl_str(path), cl_str(entry));
      len = bytes != 0 ? ((jc_array *)(intptr_t)bytes)->length : 0;
    } else {
      size_t cap = plen + strlen(entry) + 2;
      char *full = (char *)GC_MALLOC(cap);
      snprintf(full, cap, "%s/%s", path, entry);
      if (!path_is_file(full)) continue;
      bytes = read_file_bytes_obj(full, &len);
    }
    if (bytes != 0 && len > 0) {
      int32_t manifest_sealed = is_jar ? jc_jar_manifest_sealed(cl_str(path), internal) : 0;
      int64_t defined = jc_classloader_defineClass_source(loader, nameStr, bytes, 0, len,
                                                           path, manifest_sealed);
      return defined;
    }
  }
  return 0;
}

static int64_t url_find_class(int64_t loader, int64_t nameStr, const char *internal) {
  int64_t raw = raw_path_find_class(loader, nameStr, internal);
  if (raw != 0) return raw;
  jc_loader_state *st = state_for(loader, 0);
  if (st == NULL || st->urls == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)st->urls;
  size_t entryLen = strlen(internal) + 7;
  char *entry = (char *)GC_MALLOC(entryLen);
  snprintf(entry, entryLen, "%s.class", internal);
  for (int32_t i = 0; i < a->length; i++) {
    int64_t url = *(int64_t *)(a->data + (size_t)i * 8);
    if (url == 0) continue;
    int32_t isJar = 0;
    char *path = url_local_path(url, &isJar);
    if (path == NULL) continue;
    int32_t len = 0;
    int64_t bytes = 0;
    if (isJar) {
      if (!path_is_file(path)) continue;
      bytes = jc_zip_read_entry_bytes(cl_str(path), cl_str(entry));
      len = bytes != 0 ? ((jc_array *)(intptr_t)bytes)->length : 0;
    } else {
      size_t cap = strlen(path) + strlen(entry) + 2;
      char *full = (char *)GC_MALLOC(cap);
      if (path[0] != '\0' && path[strlen(path) - 1] == '/')
        snprintf(full, cap, "%s%s", path, entry);
      else
        snprintf(full, cap, "%s/%s", path, entry);
      if (!path_is_file(full)) continue;
      bytes = read_file_bytes_obj(full, &len);
    }
    if (bytes != 0 && len > 0) {
      char *source = cl_to_utf8(jc_url_toString(url));
      int32_t manifest_sealed = 0;
      int64_t signers = 0;
      if (isJar) {
        manifest_sealed = jc_jar_manifest_sealed(cl_str(path), internal);
        signers = jc_sign_verify_jar(cl_str(path), entry, bytes);
      }
      int64_t defined = jc_classloader_defineClass_source(loader, nameStr, bytes, 0, len,
                                                           source, manifest_sealed);
      if (defined != 0)
        jc_sign_attach_class((jc_class *)(intptr_t)defined, source, signers);
      return defined;
    }
  }
  return 0;
}

void jc_classloader_append_search_path(int64_t loader, const char *path) {
  if (path == NULL || path[0] == '\0') return;
  if (loader == 0) {
    /* Appended bootstrap classes are visible through the system fallback
     * lookup as well as the bootstrap state. */
    jc_classloader_append_search_path(system_loader_obj(), path);
  }
  jc_loader_state *st = loader == 0 ? bootstrap_state_unlocked() : state_for(loader, 1);
  if (st == NULL) return;
  int64_t url = 0;
  char spec[2048];
  if (path[0] == '/') snprintf(spec, sizeof spec, "file:%s", path);
  else snprintf(spec, sizeof spec, "file:///%s", path);
  url = new_url_from_spec(spec);
  if (url == 0) return;
  jc_class *arrk = jc_class_for_name("[Ljava/net/URL;");
  if (arrk == NULL) return;
  int32_t oldn = 0;
  jc_array *old = st->urls != 0 ? (jc_array *)(intptr_t)st->urls : NULL;
  if (old != NULL) oldn = old->length;
  jc_array *a = (jc_array *)jc_newarray(arrk, oldn + 1, 8);
  if (old != NULL && oldn > 0) memcpy(a->data, old->data, (size_t)oldn * 8);
  *(int64_t *)(a->data + (size_t)oldn * 8) = url;
  st->urls = (int64_t)(intptr_t)a;
}

void jc_classloader_append_raw_path(int64_t loader, const char *path) {
  if (path == NULL || path[0] == '\0') return;
  if (loader == 0) loader = system_loader_obj();
  jc_loader_state *st = state_for(loader, 1);
  if (st == NULL) return;
  if (st->raw_path_count == st->raw_path_cap) {
    int32_t ncap = st->raw_path_cap > 0 ? st->raw_path_cap * 2 : 4;
    char **grown = (char **)realloc(st->raw_paths, sizeof(char *) * (size_t)ncap);
    if (grown == NULL) return;
    st->raw_paths = grown;
    st->raw_path_cap = ncap;
  }
  char *copy = (char *)malloc(strlen(path) + 1);
  if (copy == NULL) return;
  strcpy(copy, path);
  st->raw_paths[st->raw_path_count++] = copy;
}

/* --------------------------------------------------------- loadClass */

static int64_t throw_cnfe(const char *name) {
  cl_throw("java/lang/ClassNotFoundException", name != NULL ? name : "");
  return 0;
}

int64_t jc_classloader_loadClass(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  return jc_classloader_v_loadClass2(loader, name, 0);
}

static int64_t loadClass2_impl(int64_t loader, int64_t name, int32_t resolve) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  char *utf8 = cl_to_utf8(name);
  char *internal = normalize_class_name(utf8);
  jc_loader_state *st = state_for(loader, 1);
  if (internal[0] == '[') {
    jc_class *ak = jc_class_for_name(internal);
    if (ak != NULL) return (int64_t)(intptr_t)ak;
  }
  jc_class *already = loader_find_loaded(loader, internal);
  if (already != NULL) return (int64_t)(intptr_t)already;
  if (st->module_first) {
    int64_t r = jc_try_call2((void *)jc_classloader_v_findClass, loader, name);
    if (r != 0) {
      loader_record_loaded(loader, (jc_class *)(intptr_t)r);
      return r;
    }
  }
  if (st->parent != 0) {
    void *ov = find_override(st->parent, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    int64_t r = 0;
    if (ov != NULL)
      r = jc_try_call2(ov, st->parent, name);
    else
      r = jc_try_call2((void *)jc_classloader_loadClass, st->parent, name);
    if (r != 0) {
      loader_record_loaded(loader, (jc_class *)(intptr_t)r);
      return r;
    }
  } else if (st->kind == JC_LOADER_SYSTEM || st->kind == JC_LOADER_PLATFORM) {
    jc_class *k = jc_class_for_name(internal);
    if (k != NULL) {
      loader_record_loaded(loader, k);
      return (int64_t)(intptr_t)k;
    }
  }
  if (st->module_first && st->kind == JC_LOADER_URL) {
    int64_t r = jc_try_call2((void *)jc_classloader_v_findClass, loader, name);
    if (r != 0) {
      loader_record_loaded(loader, (jc_class *)(intptr_t)r);
      return r;
    }
  }
  int64_t r = jc_classloader_v_findClass(loader, name);
  if (r != 0) {
    loader_record_loaded(loader, (jc_class *)(intptr_t)r);
    return r;
  }
  (void)resolve;
  return throw_cnfe(utf8);
}

int64_t jc_classloader_loadClass2(int64_t loader, int64_t name, int32_t resolve) {
  char *key = NULL;
  if (loader != 0 && name != 0 && jc_classloader_isParallelCapable(loader)) {
    key = normalize_class_name(cl_to_utf8(name));
  }
  gate_acquire(loader, key);
  int64_t out = 0;
  if (jc_try_invoke3((void *)loadClass2_impl, loader, name, resolve, &out)) {
    gate_release(loader, key);
    jc_throw(out);
    return 0;
  }
  gate_release(loader, key);
  return out;
}

int64_t jc_classloader_v_loadClass(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_loadClass(loader, name);
}

int64_t jc_classloader_v_loadClass2(int64_t loader, int64_t name, int32_t resolve) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "loadClass", "(Ljava/lang/String;Z)Ljava/lang/Class;");
  if (ov != NULL) return call_fn3(ov, loader, name, resolve != 0 ? 1 : 0);
  return jc_classloader_loadClass2(loader, name, resolve);
}

int64_t jc_classloader_findLoadedClass(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  char *internal = normalize_class_name(cl_to_utf8(name));
  jc_class *k = loader_find_loaded(loader, internal);
  return k != NULL ? (int64_t)(intptr_t)k : 0;
}

void jc_classloader_set_module_loader(int64_t loader) {
  jc_loader_state *st = state_for(loader, 1);
  st->module_first = 1;
}

int64_t jc_classloader_findClass(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  jc_loader_state *st = state_for(loader, 1);
  char *utf8 = cl_to_utf8(name);
  char *internal = normalize_class_name(utf8);
  if (st->kind == JC_LOADER_URL) {
    int64_t r = url_find_class(loader, name, internal);
    if (r != 0) return r;
  } else if (st->kind == JC_LOADER_SYSTEM || st->kind == JC_LOADER_PLATFORM) {
    jc_class *k = jc_class_for_name(internal);
    if (k != NULL) return (int64_t)(intptr_t)k;
    if (st->urls != 0 || st->raw_path_count > 0) {
      int64_t r = url_find_class(loader, name, internal);
      if (r != 0) return r;
    }
  }
  return throw_cnfe(utf8);
}

int64_t jc_classloader_v_findClass(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "findClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_findClass(loader, name);
}

/* --------------------------------------------------------- defineClass */

static int32_t name_is_bootstrap(const char *n) {
  if (n == NULL) return 1;
  return strncmp(n, "java/", 5) == 0 || strncmp(n, "javax/", 6) == 0 ||
         strncmp(n, "jdk/", 4) == 0 || strncmp(n, "sun/", 4) == 0 ||
         strncmp(n, "com/sun/", 8) == 0;
}

static jc_class *clone_resolve_related(jc_class *related, int64_t loader) {
  if (related == NULL) return NULL;
  if (name_is_bootstrap(related->name)) return related;
  jc_class *existing = resolve_loaded_under(related, loader);
  if (existing != related) return existing;
  int64_t nameObj = cl_str(related->name);
  int64_t loaded = jc_try_call2((void *)jc_classloader_v_loadClass, loader, nameObj);
  if (loaded != 0) {
    jc_class *k = (jc_class *)(intptr_t)loaded;
    if (strcmp(k->name, related->name) == 0) return k;
  }
  loaded = jc_try_call2((void *)jc_classloader_v_findClass, loader, nameObj);
  if (loaded != 0) {
    jc_class *k = (jc_class *)(intptr_t)loaded;
    if (strcmp(k->name, related->name) == 0) return k;
  }
  return related;
}

static jc_class *clone_class_for_loader(jc_class *canonical, int64_t loader) {
  if (canonical == NULL) return NULL;
  jc_class *clone = (jc_class *)GC_MALLOC(sizeof(jc_class));
  *clone = *canonical;
  __atomic_store_n(&jc_has_custom_loaders, 1, __ATOMIC_RELEASE);
  jc_class_ptr_register(clone);
  clone->meta = NULL;
  clone->vtable = NULL;
  clone->ifaces = NULL;
  loader_lock();
  jc_loader_state *owner = loader == 0 ? bootstrap_state_unlocked()
                                       : state_for_unlocked(loader, 1);
  jc_class_meta *meta = (jc_class_meta *)GC_MALLOC(sizeof(jc_class_meta));
  memset(meta, 0, sizeof *meta);
  meta->cls = clone;
  meta->canonical = canonical;
  meta->owner = owner;
  meta->loader = loader;
  meta->cp_source = canonical->cp;
  meta->runtime_class = 1;
  clone->meta = meta;
  clone->cp = canonical->cp;
  meta->next = owner->classes;
  owner->classes = meta;
  meta_registry_add_locked(clone, owner);
  jc_method_area_track(meta, JC_MA_CLASS, clone, sizeof(jc_class));
  jc_method_area_track(meta, JC_MA_CLASS_META, meta, sizeof(jc_class_meta));
  g_runtime_loaded++;
  g_runtime_total++;
  if (canonical->vtable != NULL && canonical->vtable_len > 0) {
    size_t bytes = sizeof(void *) * (size_t)canonical->vtable_len;
    void **vt = (void **)jc_method_area_alloc(meta, JC_MA_VTABLE, bytes);
    if (vt != NULL) {
      memcpy(vt, canonical->vtable, bytes);
      clone->vtable = vt;
    }
  }
  if (canonical->ifaces != NULL && canonical->iface_count > 0) {
    size_t mapBytes = sizeof(jc_iface_map) * (size_t)canonical->iface_count;
    jc_iface_map *maps = (jc_iface_map *)jc_method_area_alloc(meta, JC_MA_ITABLE, mapBytes);
    if (maps != NULL) {
      memcpy(maps, canonical->ifaces, mapBytes);
      for (int32_t i = 0; i < canonical->iface_count; i++) {
        if (maps[i].methods != NULL && maps[i].count > 0) {
          size_t methodBytes = sizeof(jc_iface_method) * (size_t)maps[i].count;
          jc_iface_method *mm = (jc_iface_method *)jc_method_area_alloc(
              meta, JC_MA_ITABLE, methodBytes);
          if (mm != NULL) {
            memcpy(mm, maps[i].methods, methodBytes);
            maps[i].methods = mm;
          } else {
            maps[i].methods = NULL;
            maps[i].count = 0;
          }
        } else {
          maps[i].methods = NULL;
        }
      }
      clone->ifaces = maps;
    }
  }
  if (canonical->cp != NULL) jc_method_area_const_pool(clone);
  loader_unlock();

  if (canonical->super != NULL && !name_is_bootstrap(canonical->super->name)) {
    clone->super = clone_resolve_related(canonical->super, loader);
  }
  if (clone->ifaces != NULL) {
    for (int32_t i = 0; i < canonical->iface_count; i++) {
      jc_class *ifc = clone->ifaces[i].iface;
      if (ifc != NULL && !name_is_bootstrap(ifc->name)) {
        clone->ifaces[i].iface = clone_resolve_related(ifc, loader);
      }
    }
  }
  return clone;
}

int64_t jc_classloader_defineClass_source(int64_t loader, int64_t name, int64_t bytes,
                                               int32_t off, int32_t len, const char *source,
                                               int32_t manifest_sealed) {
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
  jc_class *canonical = jc_validate_class_bytes(name, bytes, off, len);
  if (canonical == NULL) {
    jc_class *dyn = transformed != 0
                        ? jc_dynamic_define_from_transformed_bytes(loader, name, bytes, off, len)
                        : jc_dynamic_define_from_bytes(loader, name, bytes, off, len);
    if (dyn == NULL) return 0;
    if (loader == 0) {
      return (int64_t)(intptr_t)dyn;
    }
    jc_package_check_define(loader, dyn->name, source, manifest_sealed);
    loader_record_loaded(loader, dyn);
    return (int64_t)(intptr_t)dyn;
  }
  if (loader == 0) {
    /* NULL loader means the bootstrap loader.  The compiled world already
       contains the canonical class, so give bootstrap definitions their own
       loaderless copy and enforce per-loader duplicate detection. */
    jc_class *existing = NULL;
    loader_lock();
    jc_loader_state *bootstrap = bootstrap_state_unlocked();
    for (jc_class_meta *m = bootstrap->classes; m != NULL; m = m->next) {
      if (m->canonical == canonical && m->loader == 0) {
        existing = m->cls;
        break;
      }
    }
    loader_unlock();
    if (existing != NULL) {
      char msg[600];
      snprintf(msg, sizeof msg, "attempted duplicate class definition for %s", canonical->name);
      cl_throw("java/lang/LinkageError", msg);
      return 0;
    }
    jc_class *k = clone_class_for_loader(canonical, 0);
    return (int64_t)(intptr_t)k;
  }
  if (loader_find_loaded(loader, canonical->name) != NULL) {
    char msg[600];
    snprintf(msg, sizeof msg, "attempted duplicate class definition for %s", canonical->name);
    cl_throw("java/lang/LinkageError", msg);
    return 0;
  }
  jc_package_check_define(loader, canonical->name, source, manifest_sealed);
  jc_loader_state *st = state_for(loader, 1);
  jc_class *k = canonical;
  if (st->kind != JC_LOADER_SYSTEM && st->kind != JC_LOADER_PLATFORM) {
    k = clone_class_for_loader(canonical, loader);
  }
  loader_record_loaded(loader, k);
  return (int64_t)(intptr_t)k;
}

static int64_t define_impl(int64_t loader, int64_t name, int64_t bytes,
                           int32_t off, int32_t len) {
  return jc_classloader_defineClass_source(loader, name, bytes, off, len, NULL, 0);
}

int64_t jc_classloader_defineClass(int64_t loader, int64_t name, int64_t bytes,
                                   int32_t off, int32_t len) {
  return define_impl(loader, name, bytes, off, len);
}

int64_t jc_classloader_defineClass_pd(int64_t loader, int64_t name, int64_t bytes,
                                      int32_t off, int32_t len, int64_t pd) {
  (void)pd;
  return define_impl(loader, name, bytes, off, len);
}

static int64_t define_class_jni_call(int64_t loader, int64_t name, int64_t bytes,
                                     int64_t off, int64_t len, int64_t a5, int64_t a6,
                                     int64_t a7) {
  (void)a5; (void)a6; (void)a7;
  return jc_classloader_defineClass(loader, name, bytes, (int32_t)off, (int32_t)len);
}

/* Raw-byte entry point for JNI DefineClass.  Builds the Java name/byte[]
   arguments and reuses the regular defineClass path, returning any thrown
   exception through *exc instead of unwinding across native frames. */
int64_t jc_classloader_defineClass_jni(int64_t loader, const char *name,
                                       const uint8_t *buf, int32_t len, int64_t *exc) {
  if (exc != NULL) *exc = 0;
  jc_class *arrk = jc_class_for_name("[B");
  if (arrk == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(arrk, len, 1);
  if (a == NULL) return 0;
  if (len > 0 && buf != NULL) memcpy(a->data, buf, (size_t)len);
  int64_t nameObj = name != NULL ? cl_str(name) : 0;
  int64_t argv[8] = {loader, nameObj, (int64_t)(intptr_t)a, 0, len, 0, 0, 0};
  int64_t out = 0;
  if (jc_call_with_loader_caught(NULL, (void *)define_class_jni_call, argv, 5, &out) != 0) {
    if (exc != NULL) *exc = out;
    return 0;
  }
  return out;
}

/* ---------------------------------------------------------- resources */

static char *normalize_resource_name(int64_t nameStr) {
  char *name = cl_to_utf8(nameStr);
  if (name != NULL && name[0] == '/') name++;
  return name;
}

int64_t jc_classloader_findResource(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  char *nameC = normalize_resource_name(name);
  if (nameC == NULL) return 0;
  jc_loader_state *st = state_for(loader, 1);
  if (st->kind == JC_LOADER_SYSTEM) {
    int32_t len = 0;
    if (jc_find_resource(nameC, &len) == NULL) return 0;
    const char *url = jc_find_resource_url(nameC);
    return url != NULL ? new_url_from_spec(url) : 0;
  }
  if (st->kind == JC_LOADER_URL) return url_find_resource(st->urls, nameC);
  return 0;
}

int64_t jc_classloader_v_findResource(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "findResource", "(Ljava/lang/String;)Ljava/net/URL;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_findResource(loader, name);
}

int64_t jc_classloader_getResource(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  jc_loader_state *st = state_for(loader, 1);
  if (st->parent != 0) {
    int64_t r = jc_classloader_v_getResource(st->parent, name);
    if (r != 0) return r;
  }
  return jc_classloader_v_findResource(loader, name);
}

int64_t jc_classloader_v_getResource(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "getResource", "(Ljava/lang/String;)Ljava/net/URL;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_getResource(loader, name);
}

static int64_t open_url_stream_direct(int64_t url) {
  if (url == 0) return 0;
  char *proto = cl_to_utf8(jc_url_getProtocol(url));
  if (proto == NULL) return 0;
  if (strcmp(proto, "file") == 0) {
    char *path = cl_to_utf8(jc_url_getPath(url));
    if (path == NULL) return 0;
    int32_t len = 0;
    int64_t bytes = read_file_bytes_obj(path, &len);
    if (bytes == 0) return 0;
    jc_array *a = (jc_array *)(intptr_t)bytes;
    return jc_input_stream_bytes(a->data, a->length);
  }
  if (strcmp(proto, "jar") == 0) {
    char *spec = cl_to_utf8(jc_url_toString(url));
    if (spec == NULL) return 0;
    const char *p = spec;
    if (strncmp(p, "jar:", 4) == 0) p += 4;
    if (strncmp(p, "file:", 5) == 0) p += 5;
    if (p[0] == '/' && p[1] == '/') p += 2;
    const char *bang = strstr(p, "!/");
    if (bang == NULL) return 0;
    size_t plen = (size_t)(bang - p);
    char *path = (char *)GC_MALLOC(plen + 1);
    memcpy(path, p, plen);
    path[plen] = '\0';
    const char *entry = bang + 2;
    while (*entry == '/') entry++;
    if (!path_is_file(path)) return 0;
    int64_t bytes = jc_zip_read_entry_bytes(cl_str(path), cl_str(entry));
    if (bytes == 0) return 0;
    jc_array *a = (jc_array *)(intptr_t)bytes;
    return jc_input_stream_bytes(a->data, a->length);
  }
  if (strcmp(proto, "jrt") == 0) {
    char *spec = cl_to_utf8(jc_url_toString(url));
    if (spec == NULL) return 0;
    const char *p = spec;
    if (strncmp(p, "jrt:", 4) == 0) p += 4;
    while (*p == '/') p++;
    if (strncmp(p, "jc-data/", 8) == 0) {
      const char *data = NULL;
      int32_t len = jc_security_builtin_resource(p + 8, &data);
      if (len >= 0) return jc_input_stream_bytes(data, len);
    }
  }
  return 0;
}

int64_t jc_classloader_getResourceAsStream(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  jc_loader_state *st = state_for(loader, 1);
  if (st->kind == JC_LOADER_SYSTEM) {
    char *nameC = normalize_resource_name(name);
    int32_t len = 0;
    const char *data = jc_find_resource(nameC, &len);
    if (data != NULL) return jc_input_stream_bytes(data, len);
  }
  int64_t url = jc_classloader_v_getResource(loader, name);
  if (url == 0) return 0;
  return open_url_stream_direct(url);
}

int64_t jc_classloader_v_getResourceAsStream(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_getResourceAsStream(loader, name);
}

static void append_enum_to_list(int64_t list, int64_t en) {
  if (en == 0) return;
  jc_class *k = jc_class_of(en);
  if (k != NULL && k->name != NULL && strcmp(k->name, "jc/EntryEnum") == 0) {
    while (jc_enum_hasMore(en)) jc_list_add(list, jc_enum_next(en));
    return;
  }
  jc_class *iface = jc_class_for_name("java/util/Enumeration");
  if (iface == NULL) return;
  void *has = jc_itab_lookup_opt(k, iface, "hasMoreElements", "()Z");
  void *next = jc_itab_lookup_opt(k, iface, "nextElement", "()Ljava/lang/Object;");
  if (has == NULL || next == NULL) return;
  while (((int64_t (*)(int64_t))has)(en)) {
    jc_list_add(list, ((int64_t (*)(int64_t))next)(en));
  }
}

static int64_t make_enum_from_list(int64_t list) {
  jc_class *ek = jc_class_for_name("jc/EntryEnum");
  if (ek == NULL) return list;
  jc_object *en = (jc_object *)jc_alloc(ek);
  *(int64_t *)((char *)en + 8) = list;
  *(int32_t *)((char *)en + 16) = 0;
  return (int64_t)(intptr_t)en;
}

int64_t jc_classloader_findResources(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  char *nameC = normalize_resource_name(name);
  jc_loader_state *st = state_for(loader, 1);
  if (st->kind == JC_LOADER_SYSTEM) {
    int32_t len = 0;
    if (jc_find_resource(nameC, &len) != NULL) {
      const char *url = jc_find_resource_url(nameC);
      if (url != NULL) {
        int64_t u = new_url_from_spec(url);
        if (u != 0) jc_list_add(list, u);
      }
    }
  } else if (st->kind == JC_LOADER_URL) {
    url_find_all_resources(st->urls, nameC, list);
  }
  return make_enum_from_list(list);
}

int64_t jc_classloader_v_findResources(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "findResources", "(Ljava/lang/String;)Ljava/util/Enumeration;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_findResources(loader, name);
}

int64_t jc_classloader_getResources(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_loader_state *st = state_for(loader, 1);
  if (st->parent != 0) {
    int64_t parentEnum = jc_classloader_v_getResources(st->parent, name);
    append_enum_to_list(list, parentEnum);
  }
  int64_t ownEnum = jc_classloader_v_findResources(loader, name);
  append_enum_to_list(list, ownEnum);
  return make_enum_from_list(list);
}

int64_t jc_classloader_v_getResources(int64_t loader, int64_t name) {
  if (loader == 0) jc_throw_null();
  void *ov = find_override(loader, "getResources", "(Ljava/lang/String;)Ljava/util/Enumeration;");
  if (ov != NULL) return call_fn2(ov, loader, name);
  return jc_classloader_getResources(loader, name);
}

int64_t jc_classloader_getSystemResource(int64_t name) {
  return jc_classloader_v_getResource(system_loader_obj(), name);
}

int64_t jc_classloader_getSystemResourceAsStream(int64_t name) {
  return jc_classloader_v_getResourceAsStream(system_loader_obj(), name);
}

int64_t jc_classloader_getSystemResources(int64_t name) {
  return jc_classloader_v_getResources(system_loader_obj(), name);
}

/* Class.getResource/getResourceAsStream and the legacy wrapper. */
static int64_t class_resource_name(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  char *n = cl_to_utf8(name);
  if (n[0] == '/') return cl_str(n + 1);
  const char *clsName = ((jc_class *)(intptr_t)cls)->name;
  const char *slash = clsName != NULL ? strrchr(clsName, '/') : NULL;
  if (slash == NULL) return cl_str(n);
  size_t pkg = (size_t)(slash - clsName) + 1;
  size_t cap = pkg + strlen(n) + 1;
  char *buf = (char *)GC_MALLOC(cap);
  memcpy(buf, clsName, pkg);
  strcpy(buf + pkg, n);
  return cl_str(buf);
}

int64_t jc_class_getResource(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t resName = class_resource_name(cls, name);
  int64_t loader = jc_class_get_classloader(cls);
  if (loader == 0) loader = system_loader_obj();
  return jc_classloader_v_getResource(loader, resName);
}

int64_t jc_class_resource_stream(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t resName = class_resource_name(cls, name);
  int64_t loader = jc_class_get_classloader(cls);
  if (loader == 0) loader = system_loader_obj();
  return jc_classloader_v_getResourceAsStream(loader, resName);
}

int64_t jc_classloader_resource_stream(int64_t loader, int64_t name) {
  return jc_classloader_v_getResourceAsStream(loader, name);
}


/* Helpers used by the runtime bytecode interpreter for loader bookkeeping. */
jc_class *jc_classloader_find_loaded_by_name(int64_t loader, const char *name) {
  if (loader == 0 || name == NULL) return NULL;
  return loader_find_loaded(loader, name);
}

void jc_classloader_record_dynamic(int64_t loader, jc_class *k) {
  if (k == NULL) return;
  if (loader != 0) loader_record_loaded(loader, k);
}

void jc_classloader_bind_dynamic(jc_class *k, int64_t loader) {
  if (k == NULL || loader == 0) return;
  jc_class_register_runtime(k, loader);
}
