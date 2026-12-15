/* Minimal Java runtime for jc compiled programs. */
#include "jc.h"

#include <ctype.h>
#include <float.h>
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <wctype.h>

/* ---------------------------------------------------------------- classes */

static jc_class **g_classes;
static int32_t g_class_count;

void jc_register_classes(jc_class **classes, int32_t count) {
  g_classes = classes;
  g_class_count = count;
}

jc_class *jc_class_for_name(const char *name) {
  for (int32_t i = 0; i < g_class_count; i++) {
    if (strcmp(g_classes[i]->name, name) == 0) return g_classes[i];
  }
  return NULL;
}

static jc_class *g_npe, *g_aioobe, *g_arith, *g_cce, *g_negarr, *g_throwable;
static jc_class *g_string, *g_sb, *g_printstream;
static jc_class *g_integer, *g_long, *g_short, *g_byte, *g_floatbox, *g_doublebox, *g_boolean, *g_character;
static jc_class *g_enum;
static jc_class *g_list_class;

static void format_double(char *out, size_t n, double d);
static void format_float(char *out, size_t n, float f);
static int is_boxed(jc_class *k);
int64_t jc_bigdec_double_of(int64_t o);
int64_t jc_sb_to_string_of(int64_t o);
int64_t jc_writer_to_string_of(int64_t o);
int64_t jc_map_entrySet(int64_t m);
static int64_t w_entry_getKey(int64_t o);
static int64_t w_entry_getValue(int64_t o);
static int64_t w_entry_setValue(int64_t o, int64_t v);
int64_t jc_big_to_string_of(int64_t o);
int64_t jc_bigdec_to_string_of(int64_t o);
static jc_string *as_str(int64_t s);
static int64_t boxed_value(jc_object *obj);
static double d_of_bits(int64_t bits);
static int64_t bits_of_d(double d);
static int32_t is_cow_list_obj(int64_t o);
static int32_t is_cow_set_obj(int64_t o);
static int32_t is_treeset_obj(int64_t o);
static int64_t treeset_map(int64_t o);
static int32_t is_skipset_obj(int64_t o);
static int32_t is_skipmap_obj(int64_t o);

static void bind_builtins(void) {
  g_npe = jc_class_for_name("java/lang/NullPointerException");
  g_aioobe = jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException");
  g_arith = jc_class_for_name("java/lang/ArithmeticException");
  g_cce = jc_class_for_name("java/lang/ClassCastException");
  g_negarr = jc_class_for_name("java/lang/NegativeArraySizeException");
  g_throwable = jc_class_for_name("java/lang/Throwable");
  g_string = jc_class_for_name("java/lang/String");
  g_sb = jc_class_for_name("java/lang/StringBuilder");
  g_printstream = jc_class_for_name("java/io/PrintStream");
  g_integer = jc_class_for_name("java/lang/Integer");
  g_long = jc_class_for_name("java/lang/Long");
  g_short = jc_class_for_name("java/lang/Short");
  g_byte = jc_class_for_name("java/lang/Byte");
  g_floatbox = jc_class_for_name("java/lang/Float");
  g_doublebox = jc_class_for_name("java/lang/Double");
  g_boolean = jc_class_for_name("java/lang/Boolean");
  g_character = jc_class_for_name("java/lang/Character");
  g_enum = jc_class_for_name("java/lang/Enum");
  g_list_class = jc_class_for_name("java/util/ArrayList");
}

/* ---------------------------------------------------------------- frames */

typedef struct jc_frame {
  jmp_buf env;
  struct jc_frame *prev;
  int32_t pc;
  int32_t line;
  int32_t armed; /* a setjmp target exists for this frame */
  const char *cls;
  const char *method;
} jc_frame;

static _Thread_local jc_frame *g_frames;
static _Thread_local int64_t g_pending;
static _Thread_local int32_t g_throw_pc = -1;

static _Thread_local int32_t g_traces;

void jc_enable_traces(void) { g_traces = 1; }

void *jc_frame_push(void) {
  jc_frame *f = (jc_frame *)malloc(sizeof(jc_frame));
  f->prev = g_frames;
  f->pc = -1;
  f->line = 0;
  f->armed = 0;
  f->cls = NULL;
  f->method = NULL;
  g_frames = f;
  return f;
}

void jc_frame_arm(void) {
  if (g_frames) g_frames->armed = 1;
}

void jc_frame_meta(const char *cls, const char *method) {
  if (g_frames == NULL) return;
  g_frames->cls = cls;
  g_frames->method = method;
}

void jc_set_pc_line(int32_t pc, int32_t line) {
  if (g_frames) {
    g_frames->pc = pc;
    g_frames->line = line;
  }
}

/* StackTraceElement layout: +8 class, +16 method, +24 file, +32 line. */
static int64_t ste_new(const char *cls, const char *method, int32_t line) {
  jc_class *k = jc_class_for_name("java/lang/StackTraceElement");
  jc_object *o = (jc_object *)jc_alloc(k);
  char buf[256];
  const char *base = cls;
  int32_t n = 0;
  while (cls[n] != 0 && n < 250) {
    buf[n] = cls[n] == '/' ? '.' : cls[n];
    if (cls[n] == '/') base = cls + n + 1;
    n++;
  }
  buf[n] = 0;
  int64_t name = (int64_t)(intptr_t)jc_string_from_utf8(buf, n);
  char file[256];
  int32_t fn = 0;
  const char *lastDollar = base;
  for (const char *p = base; *p; p++) {
    if (*p == '$') lastDollar = p + 1;
  }
  for (const char *p = lastDollar; *p && fn < 200; p++) file[fn++] = *p;
  const char *suffix = ".java";
  for (int32_t i = 0; suffix[i] && fn < 250; i++) file[fn++] = suffix[i];
  int64_t fname = (int64_t)(intptr_t)jc_string_from_utf8(file, fn);
  int64_t mname = (int64_t)(intptr_t)jc_string_from_utf8(method ? method : "?", (int32_t)strlen(method ? method : "?"));
  *(int64_t *)((char *)o + 8) = name;
  *(int64_t *)((char *)o + 16) = mname;
  *(int64_t *)((char *)o + 24) = fname;
  *(int32_t *)((char *)o + 32) = line;
  return (int64_t)(intptr_t)o;
}

/* Traces captured at throw time, keyed by the throwable object. */
#define JC_TRACE_SLOTS 64
static struct {
  int64_t obj;
  int64_t arr;
} g_trace_table[JC_TRACE_SLOTS];
static int32_t g_trace_next;

static int64_t build_trace_array(void) {
  int32_t count = 0;
  for (jc_frame *f = g_frames; f != NULL; f = f->prev) {
    if (f->cls != NULL) count++;
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t i = 0;
  for (jc_frame *f = g_frames; f != NULL && i < count; f = f->prev) {
    if (f->cls == NULL) continue;
    int64_t e = ste_new(f->cls, f->method, f->line);
    *(int64_t *)(a->data + (size_t)i * 8) = e;
    i++;
  }
  return arr;
}

static void snapshot_trace(int64_t obj) {
  if (obj == 0) return;
  int64_t arr = build_trace_array();
  int32_t slot = g_trace_next;
  g_trace_next = (g_trace_next + 1) % JC_TRACE_SLOTS;
  g_trace_table[slot].obj = obj;
  g_trace_table[slot].arr = arr;
}

int64_t jc_throwable_getStackTrace(int64_t o) {
  for (int32_t i = 0; i < JC_TRACE_SLOTS; i++) {
    if (g_trace_table[i].obj == o && o != 0) return g_trace_table[i].arr;
  }
  if (g_traces) return build_trace_array();
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  return (int64_t)(intptr_t)jc_newarray(arrk, 0, 8);
}

int64_t jc_ste_class(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_ste_method(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_ste_file(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 24); }
int32_t jc_ste_line(int64_t o) { return *(int32_t *)((char *)(intptr_t)o + 32); }

int64_t jc_ste_toString(int64_t o) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_ste_class(o));
  jc_sb_append_str(sb, jc_string_from_utf8(".", 1));
  jc_sb_append_str(sb, jc_ste_method(o));
  jc_sb_append_str(sb, jc_string_from_utf8("(", 1));
  jc_sb_append_str(sb, jc_ste_file(o));
  jc_sb_append_str(sb, jc_string_from_utf8(":", 1));
  jc_sb_append_str(sb, jc_int_to_string(jc_ste_line(o)));
  jc_sb_append_str(sb, jc_string_from_utf8(")", 1));
  return jc_sb_to_string(sb);
}

void jc_frame_pop(void) {
  jc_frame *f = g_frames;
  if (f == NULL) return;
  g_frames = f->prev;
  free(f);
}

void jc_set_pc(int32_t pc) {
  if (g_frames) g_frames->pc = pc;
}

int32_t jc_get_pc(void) { return g_throw_pc; }

/* ---------------------------------------------------------------- init */

/* Per-thread allocation cache. Small objects are handed out from batches
   obtained with GC_malloc_many instead of taking the collector lock for every
   allocation. Each block is still an independently collected Boehm object, so
   weak links and finalizers retain per-object semantics (unlike carving Java
   objects out of one slab). The global list keeps cached blocks visible to the
   collector; thread exit removes the cache so its remaining blocks can be
   collected. */
#ifndef JC_NO_GC
#define JC_TLAB_MAX 512
#define JC_TLAB_GRAIN 16
#define JC_TLAB_CLASSES (JC_TLAB_MAX / JC_TLAB_GRAIN)

typedef struct jc_tlab {
  struct jc_tlab *next;
  void *free_list[JC_TLAB_CLASSES];
} jc_tlab;

static jc_tlab *g_tlabs;
static pthread_mutex_t g_tlab_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_key_t g_tlab_key;
static int32_t g_tlab_key_ready;
static _Thread_local jc_tlab *tls_tlab;

static void jc_tlab_thread_exit(void *p) {
  jc_tlab *t = (jc_tlab *)p;
  tls_tlab = NULL;
  if (t == NULL) return;
  pthread_mutex_lock(&g_tlab_lock);
  jc_tlab **pp = &g_tlabs;
  while (*pp != NULL && *pp != t) pp = &(*pp)->next;
  if (*pp == t) *pp = t->next;
  pthread_mutex_unlock(&g_tlab_lock);
}

static jc_tlab *jc_tlab_get(void) {
  jc_tlab *t = tls_tlab;
  if (t != NULL) return t;
  t = (jc_tlab *)GC_MALLOC(sizeof(jc_tlab));
  if (t == NULL) return NULL;
  pthread_mutex_lock(&g_tlab_lock);
  t->next = g_tlabs;
  g_tlabs = t;
  pthread_mutex_unlock(&g_tlab_lock);
  tls_tlab = t;
  if (g_tlab_key_ready) pthread_setspecific(g_tlab_key, t);
  return t;
}

static void *jc_tlab_refill(jc_tlab *t, int32_t idx, size_t cls) {
  void *list = GC_malloc_many(cls);
  if (list == NULL) return GC_MALLOC(cls);
  /* GC_malloc_many links blocks through their first word; leave that link
     intact and clear the rest so cached blocks do not retain stale pointers. */
  for (void *p = list; p != NULL;) {
    void *next = *(void **)p;
    memset((char *)p + sizeof(void *), 0, cls - sizeof(void *));
    *(void **)p = next;
    p = next;
  }
  void *obj = list;
  t->free_list[idx] = *(void **)obj;
  *(void **)obj = NULL;
  return obj;
}

static void *jc_gc_alloc(size_t bytes) {
  if (bytes == 0) bytes = 1;
  if (bytes <= JC_TLAB_MAX) {
    jc_tlab *t = tls_tlab;
    if (t == NULL) t = jc_tlab_get();
    if (t != NULL) {
      size_t cls = (bytes + (JC_TLAB_GRAIN - 1)) & ~(size_t)(JC_TLAB_GRAIN - 1);
      int32_t idx = (int32_t)(cls / JC_TLAB_GRAIN) - 1;
      void *p = t->free_list[idx];
      if (p != NULL) {
        t->free_list[idx] = *(void **)p;
        *(void **)p = NULL;
        return p;
      }
      return jc_tlab_refill(t, idx, cls);
    }
  }
  return GC_MALLOC(bytes);
}
#else
static void *jc_gc_alloc(size_t bytes) {
  if (bytes == 0) bytes = 1;
  return GC_MALLOC(bytes);
}
#endif

void jc_init(void) {
#ifndef JC_NO_GC
  /* Favor throughput over minimum footprint for the short-lived native
     programs: keep more free space between collections, avoid frequent full
     collections, and allow a modest amount of allocation before the first GC.
     These run before GC_INIT so they override the library defaults. */
  GC_set_free_space_divisor(2);
  GC_set_full_freq(20);
  GC_set_min_bytes_allocd(1024 * 1024);
  GC_set_time_limit(GC_TIME_UNLIMITED);
#endif
  GC_INIT();
  jc_net_init();
#ifndef JC_NO_GC
  /* Generated code may create threads that allocate through the collector. */
  GC_allow_register_threads();
  if (GC_get_heap_size() < 4u * 1024u * 1024u) {
    GC_expand_hp(4u * 1024u * 1024u - GC_get_heap_size());
  }
  if (pthread_key_create(&g_tlab_key, jc_tlab_thread_exit) == 0) {
    g_tlab_key_ready = 1;
  }
#endif
  bind_builtins();
  jc_ref_init();
}

typedef struct jc_shutdown_hook {
  int64_t thread;
  struct jc_shutdown_hook *next;
} jc_shutdown_hook;

static pthread_mutex_t g_shutdown_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_shutdown_cv = PTHREAD_COND_INITIALIZER;
/* 0 = running, 1 = hooks running, 2 = hooks complete */
static int32_t g_shutdown_state;
static jc_shutdown_hook *g_hook_head;
static jc_shutdown_hook *g_hook_tail;
static _Thread_local int32_t tls_in_shutdown_hook;

void jc_shutdown(void) {
  pthread_mutex_lock(&g_shutdown_lock);
  if (g_shutdown_state == 0) {
    g_shutdown_state = 1;
    jc_shutdown_hook *hooks = g_hook_head;
    g_hook_head = NULL;
    g_hook_tail = NULL;
    pthread_mutex_unlock(&g_shutdown_lock);
    for (jc_shutdown_hook *h = hooks; h != NULL;) {
      jc_shutdown_hook *next = h->next;
      int32_t prev = tls_in_shutdown_hook;
      tls_in_shutdown_hook = 1;
      jc_thread_run_hook(h->thread);
      tls_in_shutdown_hook = prev;
      h = next;
    }
    pthread_mutex_lock(&g_shutdown_lock);
    g_shutdown_state = 2;
    pthread_cond_broadcast(&g_shutdown_cv);
    pthread_mutex_unlock(&g_shutdown_lock);
  } else if (g_shutdown_state == 1) {
    if (!tls_in_shutdown_hook) {
      while (g_shutdown_state != 2) pthread_cond_wait(&g_shutdown_cv, &g_shutdown_lock);
    }
    pthread_mutex_unlock(&g_shutdown_lock);
    fflush(stdout);
    fflush(stderr);
    return;
  } else {
    pthread_mutex_unlock(&g_shutdown_lock);
  }
  fflush(stdout);
  fflush(stderr);
}

void jc_exit(int32_t code) {
  jc_shutdown();
  GC_gcollect();
  exit(code);
}

int64_t jc_runtime_getRuntime(void) {
  static int64_t instance;
  if (instance == 0) {
    jc_class *k = jc_class_for_name("java/lang/Runtime");
    instance = (int64_t)(intptr_t)jc_alloc(k);
  }
  return instance;
}

void jc_runtime_addShutdownHook(int64_t runtime, int64_t hook) {
  (void)runtime;
  if (hook == 0) {
    jc_throw_null();
    return;
  }
  pthread_mutex_lock(&g_shutdown_lock);
  if (g_shutdown_state != 0) {
    pthread_mutex_unlock(&g_shutdown_lock);
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "Shutdown in progress");
    return;
  }
  if (jc_thread_wasStarted(hook)) {
    pthread_mutex_unlock(&g_shutdown_lock);
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Hook already started");
    return;
  }
  for (jc_shutdown_hook *h = g_hook_head; h != NULL; h = h->next) {
    if (h->thread == hook) {
      pthread_mutex_unlock(&g_shutdown_lock);
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Hook already registered");
      return;
    }
  }
  jc_shutdown_hook *h = (jc_shutdown_hook *)GC_MALLOC(sizeof(jc_shutdown_hook));
  h->thread = hook;
  h->next = NULL;
  if (g_hook_tail != NULL) g_hook_tail->next = h;
  else g_hook_head = h;
  g_hook_tail = h;
  pthread_mutex_unlock(&g_shutdown_lock);
}

int32_t jc_runtime_removeShutdownHook(int64_t runtime, int64_t hook) {
  (void)runtime;
  if (hook == 0) {
    jc_throw_null();
    return 0;
  }
  pthread_mutex_lock(&g_shutdown_lock);
  if (g_shutdown_state != 0) {
    pthread_mutex_unlock(&g_shutdown_lock);
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "Shutdown in progress");
    return 0;
  }
  jc_shutdown_hook **pp = &g_hook_head;
  jc_shutdown_hook *prev = NULL;
  int32_t found = 0;
  while (*pp != NULL) {
    if ((*pp)->thread == hook) {
      jc_shutdown_hook *dead = *pp;
      *pp = dead->next;
      if (g_hook_tail == dead) g_hook_tail = prev;
      found = 1;
      break;
    }
    prev = *pp;
    pp = &(*pp)->next;
  }
  pthread_mutex_unlock(&g_shutdown_lock);
  return found;
}

/* ---------------------------------------------------------------- alloc */

void *jc_alloc(jc_class *k) {
  jc_object *o = (jc_object *)jc_gc_alloc((size_t)k->size);
  o->klass = k;
  if (k->finalizer != NULL) jc_finalizer_register(o, k->finalizer);
  return o;
}

void *jc_newarray(jc_class *k, int32_t len, int32_t elem_size) {
  if (len < 0) jc_throw_negarr();
  size_t bytes = sizeof(jc_array) + (size_t)len * (size_t)elem_size;
  bytes = (bytes + 7u) & ~(size_t)7u;
  jc_array *a = (jc_array *)jc_gc_alloc(bytes);
  a->klass = k;
  a->length = len;
  a->elem_size = elem_size;
  return a;
}

/* Element size derived from the array class name ("[I" -> 4, "[Ljava.." -> 8). */
static int32_t array_elem_size(jc_class *k) {
  const char *n = k && k->name ? k->name : "";
  if (n[0] == '[' && n[1] != '[') {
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

void *jc_multianewarray(jc_class *k, int32_t dims, const int32_t *lengths) {
  int32_t elem_size = array_elem_size(k);
  jc_array *a = (jc_array *)jc_newarray(k, lengths[0], elem_size);
  if (dims > 1 && a->length > 0) {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) {
      void *child = jc_multianewarray(k->component, dims - 1, lengths + 1);
      slots[i] = (int64_t)(intptr_t)child;
    }
  }
  return a;
}

/* ---------------------------------------------------------------- checks */

void *jc_obj(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return (void *)(intptr_t)obj;
}

int32_t jc_arraylength(int64_t a) {
  if (a == 0) jc_throw_null();
  return ((jc_array *)(intptr_t)a)->length;
}

static void bounds(void *a, int32_t idx) {
  if (a == NULL) jc_throw_null();
  jc_array *arr = (jc_array *)a;
  if (idx < 0 || idx >= arr->length) {
    char buf[96];
    snprintf(buf, sizeof buf, "index %d out of bounds for length %d", idx, arr->length);
    jc_throw_class(g_aioobe, buf);
  }
}

void jc_throw_index(int32_t idx, int32_t len) {
  char buf[96];
  snprintf(buf, sizeof buf, "index %d out of bounds for length %d", idx, len);
  jc_throw_class(g_aioobe, buf);
}

int64_t jc_arr_load(void *a, int32_t idx, int32_t kind) {
  bounds(a, idx);
  jc_array *arr = (jc_array *)a;
  char *p = arr->data + (size_t)idx * (size_t)arr->elem_size;
  switch (kind) {
    case JC_EL_BOOLEAN: return (int64_t)(*(uint8_t *)p != 0);
    case JC_EL_BYTE: return (int64_t)(*(int8_t *)p);
    case JC_EL_CHAR: return (int64_t)(*(uint16_t *)p);
    case JC_EL_SHORT: return (int64_t)(*(int16_t *)p);
    case JC_EL_INT: return (int64_t)(*(int32_t *)p);
    case JC_EL_LONG: return *(int64_t *)p;
    case JC_EL_REF: return *(int64_t *)p;
    case JC_EL_FLOAT: return (int64_t)(*(uint32_t *)p);
    case JC_EL_DOUBLE: return *(int64_t *)p;
  }
  return 0;
}

void jc_arr_store(void *a, int32_t idx, int64_t v, int32_t kind) {
  bounds(a, idx);
  jc_array *arr = (jc_array *)a;
  char *p = arr->data + (size_t)idx * (size_t)arr->elem_size;
  switch (kind) {
    case JC_EL_BOOLEAN: *(uint8_t *)p = (uint8_t)(v != 0); break;
    case JC_EL_BYTE: *(int8_t *)p = (int8_t)v; break;
    case JC_EL_CHAR: *(uint16_t *)p = (uint16_t)v; break;
    case JC_EL_SHORT: *(int16_t *)p = (int16_t)v; break;
    case JC_EL_INT: *(int32_t *)p = (int32_t)v; break;
    case JC_EL_LONG: *(int64_t *)p = v; break;
    case JC_EL_REF: *(int64_t *)p = v; break;
    case JC_EL_FLOAT: *(uint32_t *)p = (uint32_t)v; break;
    case JC_EL_DOUBLE: *(int64_t *)p = v; break;
  }
}

/* ---------------------------------------------------------------- classes */

jc_class *jc_class_of(int64_t obj) {
  if (obj == 0) return NULL;
  return ((jc_object *)(intptr_t)obj)->klass;
}

static int iface_is(jc_class *k, jc_class *iface) {
  if (k == iface) return 1;
  for (int32_t i = 0; i < k->iface_count; i++) {
    if (k->ifaces[i].iface == iface) return 1;
  }
  return 0;
}

/* builtin_implements covers native containers/strings whose class metadata has
 * no interface maps but which do implement the JDK interfaces. */
static int builtin_implements(jc_class *k, jc_class *iface) {
  const char *c = k->name;
  const char *i = iface->name;
  int iter = strcmp(i, "java/lang/Iterable") == 0;
  int coll = strcmp(i, "java/util/Collection") == 0 || iter;
  int list = strcmp(i, "java/util/List") == 0;
  int queue = strcmp(i, "java/util/Queue") == 0;
  int deque = strcmp(i, "java/util/Deque") == 0;
  int map = strcmp(i, "java/util/Map") == 0;
  int set = strcmp(i, "java/util/Set") == 0;
  int cmpable = strcmp(i, "java/lang/Comparable") == 0;
  int seq = strcmp(i, "java/lang/CharSequence") == 0;
  if (strcmp(c, "java/util/ArrayList") == 0) return coll || list;
  if (strcmp(c, "java/util/LinkedList") == 0) return coll || list || queue || deque;
  if (strcmp(c, "java/util/ArrayDeque") == 0) return coll || queue || deque;
  if (strcmp(c, "java/util/PriorityQueue") == 0) return coll || queue;
  if (strcmp(c, "java/util/HashMap") == 0 || strcmp(c, "java/util/LinkedHashMap") == 0 ||
      strcmp(c, "java/util/IdentityHashMap") == 0) {
    return map;
  }
  if (strcmp(c, "java/util/TreeMap") == 0) {
    return map || strcmp(i, "java/util/SortedMap") == 0 || strcmp(i, "java/util/NavigableMap") == 0;
  }
  if (strcmp(c, "java/util/TreeSet") == 0) {
    return set || coll || strcmp(i, "java/util/SortedSet") == 0 || strcmp(i, "java/util/NavigableSet") == 0;
  }
  if (strcmp(c, "java/util/Set") == 0) return set || coll;
  if (strcmp(c, "java/util/HashSet") == 0 || strcmp(c, "java/util/LinkedHashSet") == 0) {
    return set || coll || iter;
  }
  if (strcmp(c, "java/util/concurrent/CopyOnWriteArrayList") == 0) {
    return coll || list || iter;
  }
  if (strcmp(c, "java/util/concurrent/CopyOnWriteArraySet") == 0) {
    return coll || set || iter;
  }
  if (strcmp(c, "java/util/concurrent/ConcurrentSkipListMap") == 0) {
    return map || strcmp(i, "java/util/SortedMap") == 0 ||
           strcmp(i, "java/util/NavigableMap") == 0 ||
           strcmp(i, "java/util/concurrent/ConcurrentMap") == 0;
  }
  if (strcmp(c, "java/util/concurrent/ConcurrentSkipListSet") == 0) {
    return coll || set || iter || strcmp(i, "java/util/SortedSet") == 0 ||
           strcmp(i, "java/util/NavigableSet") == 0;
  }
  if (strcmp(c, "java/util/concurrent/LinkedTransferQueue") == 0 ||
      strcmp(c, "java/util/concurrent/DelayQueue") == 0 ||
      strcmp(c, "java/util/concurrent/ArrayBlockingQueue") == 0 ||
      strcmp(c, "java/util/concurrent/LinkedBlockingQueue") == 0 ||
      strcmp(c, "java/util/concurrent/PriorityBlockingQueue") == 0) {
    return coll || queue || iter || strcmp(i, "java/util/concurrent/BlockingQueue") == 0 ||
           strcmp(i, "java/util/concurrent/TransferQueue") == 0;
  }
  if (strcmp(c, "java/util/concurrent/ScheduledThreadPoolExecutor") == 0) {
    return strcmp(i, "java/util/concurrent/Executor") == 0 ||
           strcmp(i, "java/util/concurrent/ExecutorService") == 0 ||
           strcmp(i, "java/util/concurrent/ScheduledExecutorService") == 0;
  }
  if (strcmp(c, "java/util/concurrent/ExecutorCompletionService") == 0) {
    return strcmp(i, "java/util/concurrent/CompletionService") == 0;
  }
  if (strcmp(c, "java/lang/String") == 0) return seq || cmpable;
  if (strcmp(c, "java/lang/StringBuilder") == 0 || strcmp(c, "java/lang/StringBuffer") == 0) return seq;
  if (strcmp(c, "java/lang/Integer") == 0 || strcmp(c, "java/lang/Long") == 0 ||
      strcmp(c, "java/lang/Short") == 0 || strcmp(c, "java/lang/Byte") == 0 ||
      strcmp(c, "java/lang/Character") == 0 || strcmp(c, "java/lang/Boolean") == 0 ||
      strcmp(c, "java/lang/Float") == 0 || strcmp(c, "java/lang/Double") == 0 ||
      strcmp(c, "java/math/BigInteger") == 0 || strcmp(c, "java/math/BigDecimal") == 0) {
    return cmpable;
  }
  if (strcmp(c, "java/util/stream/Stream") == 0 || strcmp(c, "java/util/stream/IntStream") == 0) {
    return strcmp(i, "java/util/stream/BaseStream") == 0;
  }
  int timeType = strcmp(c, "java/time/LocalDate") == 0 || strcmp(c, "java/time/LocalTime") == 0 ||
                 strcmp(c, "java/time/LocalDateTime") == 0 || strcmp(c, "java/time/Instant") == 0;
  int adjuster = timeType || strcmp(c, "java/time/Month") == 0 || strcmp(c, "java/time/DayOfWeek") == 0;
  if (timeType) {
    if (cmpable || strcmp(i, "java/time/temporal/Temporal") == 0 ||
        strcmp(i, "java/time/temporal/TemporalAccessor") == 0) {
      return 1;
    }
  }
  if (adjuster) {
    if (strcmp(i, "java/time/temporal/TemporalAccessor") == 0 ||
        strcmp(i, "java/time/temporal/TemporalAdjuster") == 0) {
      return 1;
    }
  }
  if (strcmp(c, "java/time/Duration") == 0 || strcmp(c, "java/time/Month") == 0 ||
      strcmp(c, "java/time/DayOfWeek") == 0) {
    return cmpable;
  }
  return 0;
}

int64_t jc_checkcast(int64_t obj, jc_class *k) {
  if (obj != 0 && !jc_instanceof(obj, k)) jc_throw_classcast();
  return obj;
}

int32_t jc_instanceof(int64_t obj, jc_class *k) {
  if (obj == 0) return 0;
  if (k == NULL) return 0;
  jc_class *c = ((jc_object *)(intptr_t)obj)->klass;
  if (strcmp(k->name, "java/lang/Object") == 0) return 1;
  if (k->kind == JC_KIND_ARRAY) {
    for (; c; c = c->super) {
      if (c == k) return 1;
    }
    return 0;
  }
  for (; c; c = c->super) {
    if (c == k) return 1;
    if (iface_is(c, k)) return 1;
  }
  return builtin_implements(((jc_object *)(intptr_t)obj)->klass, k);
}

static int32_t natural_compare(int64_t a, int64_t b);

static int32_t w_cmp_natural(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return natural_compare(a, b);
}

static int32_t w_cmp_reverse(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return natural_compare(b, a);
}

enum { CMP_KEY = 0, CMP_SUB = 1, CMP_NULLS = 2, CMP_NEGATE = 3 };

typedef struct jc_cmp_step {
  int32_t kind; /* CMP_* */
  int32_t aux;  /* KEY: 0 object/1 int; NULLS: 0 first/1 last */
  int64_t fn;   /* KEY: key extractor; otherwise unused */
  int64_t cmp;  /* KEY: key comparator (0 natural); delegate/wrapped comparator */
} jc_cmp_step;

typedef struct jc_cmp_state {
  int32_t count;
  int32_t cap;
  jc_cmp_step *steps;
} jc_cmp_state;

static jc_cmp_state *cmp_state_of(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_cmp_state *st = *(jc_cmp_state **)((char *)(intptr_t)self + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static int64_t cmp_impl_new(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/ComparatorImpl"));
  jc_cmp_state *st = (jc_cmp_state *)GC_MALLOC(sizeof(jc_cmp_state));
  st->count = 0;
  st->cap = 2;
  st->steps = (jc_cmp_step *)GC_MALLOC(sizeof(jc_cmp_step) * (size_t)st->cap);
  *(jc_cmp_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

static void cmp_append(jc_cmp_state *st, jc_cmp_step step) {
  if (st->count == st->cap) {
    int32_t cap = st->cap ? st->cap * 2 : 2;
    jc_cmp_step *grown = (jc_cmp_step *)GC_MALLOC(sizeof(jc_cmp_step) * (size_t)cap);
    if (st->count > 0) memcpy(grown, st->steps, sizeof(jc_cmp_step) * (size_t)st->count);
    st->steps = grown;
    st->cap = cap;
  }
  st->steps[st->count++] = step;
}

static int is_cmp_impl(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "jc/ComparatorImpl") == 0;
}

static int64_t cmp_new_with(jc_cmp_step step) {
  int64_t o = cmp_impl_new();
  cmp_append(cmp_state_of(o), step);
  return o;
}

static int64_t cmp_copy_append(int64_t self, jc_cmp_step step) {
  if (self == 0) jc_throw_null();
  int64_t o = cmp_impl_new();
  jc_cmp_state *dst = cmp_state_of(o);
  if (is_cmp_impl(self)) {
    jc_cmp_state *src = cmp_state_of(self);
    for (int32_t i = 0; i < src->count; i++) cmp_append(dst, src->steps[i]);
  } else {
    jc_cmp_step sub = {CMP_SUB, 0, 0, self};
    cmp_append(dst, sub);
  }
  cmp_append(dst, step);
  return o;
}

static int64_t cmp_apply_key(int64_t fn, int64_t arg) {
  jc_class *iface = jc_class_for_name("java/util/function/Function");
  void *p = jc_itab_lookup(jc_class_of(fn), iface, "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, arg);
}

static int32_t cmp_apply_int_key(int64_t fn, int64_t arg) {
  jc_class *iface = jc_class_for_name("java/util/function/ToIntFunction");
  void *p = jc_itab_lookup(jc_class_of(fn), iface, "applyAsInt", "(Ljava/lang/Object;)I");
  return ((int32_t (*)(int64_t, int64_t))p)(fn, arg);
}

static int32_t cmp_call(int64_t cmp, int64_t a, int64_t b) {
  if (cmp == 0) jc_throw_null();
  jc_class *iface = jc_class_for_name("java/util/Comparator");
  void *p = jc_itab_lookup(jc_class_of(cmp), iface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  return ((int32_t (*)(int64_t, int64_t, int64_t))p)(cmp, a, b);
}

static int32_t cmp_eval_step(const jc_cmp_step *s, int64_t a, int64_t b) {
  switch (s->kind) {
    case CMP_KEY: {
      if (s->aux == 1) {
        int64_t ka = (int64_t)cmp_apply_int_key(s->fn, a);
        int64_t kb = (int64_t)cmp_apply_int_key(s->fn, b);
        if (s->cmp != 0) return cmp_call(s->cmp, ka, kb);
        return ka < kb ? -1 : (ka > kb ? 1 : 0);
      }
      int64_t ka = cmp_apply_key(s->fn, a);
      int64_t kb = cmp_apply_key(s->fn, b);
      if (s->cmp != 0) return cmp_call(s->cmp, ka, kb);
      return natural_compare(ka, kb);
    }
    case CMP_SUB:
      return cmp_call(s->cmp, a, b);
    case CMP_NULLS:
      if (a == 0 && b == 0) return 0;
      if (a == 0) return s->aux == 0 ? -1 : 1;
      if (b == 0) return s->aux == 0 ? 1 : -1;
      return s->cmp != 0 ? cmp_call(s->cmp, a, b) : 0;
    case CMP_NEGATE:
      return (int32_t)(0u - (uint32_t)cmp_call(s->cmp, a, b));
  }
  return 0;
}

int32_t jc_comparator_compare(int64_t self, int64_t a, int64_t b) {
  jc_cmp_state *st = cmp_state_of(self);
  for (int32_t i = 0; i < st->count; i++) {
    int32_t r = cmp_eval_step(&st->steps[i], a, b);
    if (r != 0) return r;
  }
  return 0;
}

int64_t jc_comparator_comparing(int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 0, fn, 0};
  return cmp_new_with(step);
}

int64_t jc_comparator_comparing_cmp(int64_t fn, int64_t cmp) {
  if (fn == 0 || cmp == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 0, fn, cmp};
  return cmp_new_with(step);
}

int64_t jc_comparator_comparing_int(int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 1, fn, 0};
  return cmp_new_with(step);
}

int64_t jc_comparator_then_comparing(int64_t self, int64_t fn) {
  if (self == 0 || fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 0, fn, 0};
  return cmp_copy_append(self, step);
}

int64_t jc_comparator_then_comparing_cmp(int64_t self, int64_t fn, int64_t cmp) {
  if (self == 0 || fn == 0 || cmp == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 0, fn, cmp};
  return cmp_copy_append(self, step);
}

int64_t jc_comparator_then_comparing_comparator(int64_t self, int64_t cmp) {
  if (self == 0 || cmp == 0) jc_throw_null();
  jc_cmp_step step = {CMP_SUB, 0, 0, cmp};
  return cmp_copy_append(self, step);
}

int64_t jc_comparator_then_comparing_int(int64_t self, int64_t fn) {
  if (self == 0 || fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 1, fn, 0};
  return cmp_copy_append(self, step);
}

int64_t jc_comparator_reversed_cmp(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_cmp_step step = {CMP_NEGATE, 0, 0, self};
  return cmp_new_with(step);
}

int64_t jc_comparator_nulls_first(int64_t cmp) {
  jc_cmp_step step = {CMP_NULLS, 0, 0, cmp};
  return cmp_new_with(step);
}

int64_t jc_comparator_nulls_last(int64_t cmp) {
  jc_cmp_step step = {CMP_NULLS, 1, 0, cmp};
  return cmp_new_with(step);
}

int64_t jc_comparator_natural(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Collections$NaturalComparator"));
  return (int64_t)(intptr_t)o;
}

int64_t jc_comparator_reverse(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Collections$ReverseComparator"));
  return (int64_t)(intptr_t)o;
}

static int64_t w_map_get(int64_t m, int64_t k) { return jc_map_get(m, k); }
static int64_t w_map_put(int64_t m, int64_t k, int64_t v) { return jc_map_put(m, k, v); }
static int64_t w_map_contains(int64_t m, int64_t k) { return jc_map_contains(m, k); }
static int64_t w_map_remove(int64_t m, int64_t k) { return jc_map_remove(m, k); }
static int64_t w_map_size(int64_t m) { return jc_map_size(m); }
static int64_t w_map_isEmpty(int64_t m) { return jc_map_isEmpty(m); }
static int64_t w_map_clear(int64_t m) { jc_map_clear(m); return 0; }
static int64_t w_map_keySet(int64_t m) { return jc_map_keySet(m); }
static int64_t w_list_add(int64_t l, int64_t v) { return jc_list_add(l, v); }
static int64_t w_list_get(int64_t l, int64_t i) { return jc_list_get(l, (int32_t)i); }
static int64_t w_list_size(int64_t l) { return jc_list_size(l); }
static int64_t w_list_clear(int64_t l) { jc_list_init(l); return 0; }
static int64_t w_list_isEmpty(int64_t l) { return jc_list_size(l) == 0; }
static int64_t w_list_addAll(int64_t l, int64_t o) { return jc_list_addAll(l, o); }
static int64_t w_list_toArray(int64_t l, int64_t a) { return jc_list_to_array(l, a); }
static int64_t w_list_iterator(int64_t l) { return jc_list_iterator(l); }
static int64_t w_iter_hasNext(int64_t i) { return jc_iter_hasNext(i); }
static int64_t w_iter_next(int64_t i) { return jc_iter_next(i); }
static int64_t w_iter_remove(int64_t i) { jc_iter_remove(i); return 0; }
static int64_t w_set_iterator(int64_t s) { return jc_set_iterator(s); }
static int64_t w_set_size(int64_t s) { return jc_set_size(s); }
static int64_t w_set_isEmpty(int64_t s) { return jc_set_isEmpty(s); }
static int64_t w_set_add(int64_t s, int64_t v) { return jc_set_add(s, v); }
static int64_t w_set_remove(int64_t s, int64_t v) { return jc_set_remove(s, v); }
static int64_t w_set_contains(int64_t s, int64_t v) { return jc_set_contains(s, v); }
static int64_t w_map_entrySet(int64_t m) { return jc_map_entrySet(m); }

static void w_threadgroup_uncaught(int64_t self, int64_t thread, int64_t exc) {
  jc_threadgroup_uncaughtException(self, thread, exc);
}

/* Native containers expose their JDK interfaces through this table. */
static void *builtin_iface_lookup(jc_class *k, jc_class *iface, const char *name, const char *desc) {
  if (!k || !iface) return NULL;
  const char *in = iface->name;
  if (strcmp(in, "java/lang/Thread$UncaughtExceptionHandler") == 0 &&
      strcmp(name, "uncaughtException") == 0 &&
      strcmp(desc, "(Ljava/lang/Thread;Ljava/lang/Throwable;)V") == 0) {
    if (strcmp(k->name, "java/lang/ThreadGroup") == 0) return (void *)w_threadgroup_uncaught;
  }
  int isMap = strcmp(in, "java/util/Map") == 0;
  int isList = strcmp(in, "java/util/List") == 0 || strcmp(in, "java/util/Collection") == 0;
  int isSet = strcmp(in, "java/util/Set") == 0;
  int isIter = strcmp(in, "java/util/Iterator") == 0;
  if (isMap) {
    if (strcmp(name, "get") == 0) return (void *)w_map_get;
    if (strcmp(name, "put") == 0) return (void *)w_map_put;
    if (strcmp(name, "containsKey") == 0) return (void *)w_map_contains;
    if (strcmp(name, "remove") == 0) return (void *)w_map_remove;
    if (strcmp(name, "size") == 0) return (void *)w_map_size;
    if (strcmp(name, "isEmpty") == 0) return (void *)w_map_isEmpty;
    if (strcmp(name, "clear") == 0) return (void *)w_map_clear;
    if (strcmp(name, "keySet") == 0) return (void *)w_map_keySet;
    if (strcmp(name, "entrySet") == 0) return (void *)w_map_entrySet;
  }
  if (strcmp(in, "java/util/Comparator") == 0 && strcmp(name, "compare") == 0) {
    if (strcmp(k->name, "java/util/Collections$ReverseComparator") == 0) return (void *)w_cmp_reverse;
    if (strcmp(k->name, "java/util/Collections$NaturalComparator") == 0) return (void *)w_cmp_natural;
  }
  if (strcmp(in, "java/util/Map$Entry") == 0) {
    if (strcmp(name, "getKey") == 0) return (void *)w_entry_getKey;
    if (strcmp(name, "getValue") == 0) return (void *)w_entry_getValue;
    if (strcmp(name, "setValue") == 0) return (void *)w_entry_setValue;
  }
  if (isList) {
    if (strcmp(name, "add") == 0) return (void *)w_list_add;
    if (strcmp(name, "get") == 0) return (void *)w_list_get;
    if (strcmp(name, "size") == 0) return (void *)w_list_size;
    if (strcmp(name, "isEmpty") == 0) return (void *)w_list_isEmpty;
    if (strcmp(name, "clear") == 0) return (void *)w_list_clear;
    if (strcmp(name, "addAll") == 0) return (void *)w_list_addAll;
    if (strcmp(name, "toArray") == 0) return (void *)w_list_toArray;
    if (strcmp(name, "iterator") == 0) return (void *)w_list_iterator;
  }
  if (isSet) {
    if (strcmp(name, "iterator") == 0) return (void *)w_set_iterator;
    if (strcmp(name, "size") == 0) return (void *)w_set_size;
    if (strcmp(name, "isEmpty") == 0) return (void *)w_set_isEmpty;
    if (strcmp(name, "add") == 0) return (void *)w_set_add;
    if (strcmp(name, "remove") == 0) return (void *)w_set_remove;
    if (strcmp(name, "contains") == 0) return (void *)w_set_contains;
  }
  if (isIter) {
    if (strcmp(name, "hasNext") == 0) return (void *)w_iter_hasNext;
    if (strcmp(name, "next") == 0) return (void *)w_iter_next;
    if (strcmp(name, "remove") == 0) return (void *)w_iter_remove;
  }
  return NULL;
}

void *jc_itab_lookup_opt(jc_class *k, jc_class *iface, const char *name, const char *desc) {
  for (jc_class *c = k; c; c = c->super) {
    for (int32_t i = 0; i < c->iface_count; i++) {
      jc_iface_map *m = &c->ifaces[i];
      if (m->iface != iface && strcmp(m->iface->name, iface->name) != 0) continue;
      for (int32_t j = 0; j < m->count; j++) {
        if (strcmp(m->methods[j].name, name) == 0 && strcmp(m->methods[j].desc, desc) == 0) {
          return m->methods[j].fn;
        }
      }
    }
  }
  return builtin_iface_lookup(k, iface, name, desc);
}

void *jc_itab_lookup(jc_class *k, jc_class *iface, const char *name, const char *desc) {
  void *fn = jc_itab_lookup_opt(k, iface, name, desc);
  if (fn) return fn;
  fprintf(stderr, "jc: no interface implementation of %s.%s%s\n", iface->name, name, desc);
  abort();
}

/* Per-call-site inline cache entries. The generated code reads the published
   entry atomically, compares its receiver class, and loads the function
   pointer; only misses call back into this resolver. A site keeps its first
   cached receiver class, so polymorphic sites miss without allocating. */
typedef struct jc_ic_entry {
  jc_class *klass;
  void *fn;
} jc_ic_entry;

void *jc_ic_resolve(jc_class *k, jc_class *iface, const char *name, const char *desc, void **cache) {
  jc_ic_entry *e = __atomic_load_n((jc_ic_entry **)cache, __ATOMIC_ACQUIRE);
  if (e && e->klass == k) return e->fn;
  void *fn = jc_itab_lookup(k, iface, name, desc);
  if (!e) {
    jc_ic_entry *n = (jc_ic_entry *)GC_MALLOC(sizeof(jc_ic_entry));
    n->klass = k;
    n->fn = fn;
    jc_ic_entry *expected = NULL;
    if (!__atomic_compare_exchange_n((jc_ic_entry **)cache, &expected, n, 0,
                                     __ATOMIC_RELEASE, __ATOMIC_ACQUIRE)) {
      /* Another thread installed an entry; if it is the same class its
         function pointer is identical, otherwise keep resolving dynamically. */
      if (expected && expected->klass == k) return expected->fn;
    }
  }
  return fn;
}

/* ---------------------------------------------------------------- strings */

static uint16_t *utf16_dup(const uint8_t *s, int32_t n, int32_t *out_len) {
  uint16_t *out = (uint16_t *)jc_gc_alloc(sizeof(uint16_t) * (size_t)(n + 1));
  int32_t o = 0;
  for (int32_t i = 0; i < n;) {
    uint32_t c = s[i++];
    if (c < 0x80) {
      /* ascii */
    } else if ((c & 0xE0) == 0xC0 && i < n) {
      c = ((c & 0x1F) << 6) | (s[i++] & 0x3F);
    } else if ((c & 0xF0) == 0xE0 && i + 1 < n) {
      c = ((c & 0x0F) << 12) | ((s[i] & 0x3F) << 6) | (s[i + 1] & 0x3F);
      i += 2;
    } else if ((c & 0xF8) == 0xF0 && i + 2 < n) {
      c = ((c & 0x07) << 18) | ((s[i] & 0x3F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
      i += 3;
    } else {
      c = 0xFFFD;
    }
    if (c >= 0x10000) {
      c -= 0x10000;
      out[o++] = (uint16_t)(0xD800 + (c >> 10));
      out[o++] = (uint16_t)(0xDC00 + (c & 0x3FF));
    } else {
      out[o++] = (uint16_t)c;
    }
  }
  out[o] = 0;
  *out_len = o;
  return out;
}

int64_t jc_string_from_utf8(const char *bytes, int32_t len) {
  int32_t n;
  jc_string *s = (jc_string *)jc_gc_alloc(sizeof(jc_string));
  s->klass = g_string;
  s->chars = utf16_dup((const uint8_t *)bytes, len, &n);
  s->length = n;
  return (int64_t)(intptr_t)s;
}

static void sb_reserve(jc_sb *sb, int32_t extra) {
  if (sb->len + extra + 1 <= sb->cap) return;
  int32_t cap = sb->cap ? sb->cap : 16;
  while (cap < sb->len + extra + 1) cap *= 2;
  uint16_t *data = (uint16_t *)jc_gc_alloc(sizeof(uint16_t) * (size_t)cap);
  if (sb->data && sb->len) memcpy(data, sb->data, sizeof(uint16_t) * (size_t)sb->len);
  sb->data = data;
  sb->cap = cap;
}

int64_t jc_sb_new(void) {
  jc_sb *sb = (jc_sb *)jc_gc_alloc(sizeof(jc_sb));
  sb->klass = g_sb;
  sb->len = 0;
  sb->cap = 0;
  sb->data = NULL;
  sb_reserve(sb, 0);
  sb->data[0] = 0;
  return (int64_t)(intptr_t)sb;
}

void jc_sb_init(int64_t sb) {
  jc_sb *p = (jc_sb *)(intptr_t)sb;
  p->len = 0;
  sb_reserve(p, 0);
  p->data[0] = 0;
}

static void sb_append_utf8(jc_sb *sb, const char *s) {
  int32_t n;
  uint16_t *u = utf16_dup((const uint8_t *)s, (int32_t)strlen(s), &n);
  sb_reserve(sb, n);
  memcpy(sb->data + sb->len, u, sizeof(uint16_t) * (size_t)n);
  sb->len += n;
  sb->data[sb->len] = 0;
}

void jc_sb_init_cap(int64_t sb, int32_t cap) {
  jc_sb *p = (jc_sb *)(intptr_t)sb;
  p->len = 0;
  p->cap = 0;
  p->data = NULL;
  sb_reserve(p, cap > 0 ? cap : 0);
  p->data[0] = 0;
}

void jc_sb_init_str(int64_t sb, int64_t s) {
  jc_sb_init(sb);
  jc_sb_append_str(sb, s);
}

void jc_sb_append_str(int64_t sb, int64_t s) {
  if (s == 0) return sb_append_utf8((jc_sb *)(intptr_t)sb, "null");
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  sb_reserve(b, str->length);
  memcpy(b->data + b->len, str->chars, sizeof(uint16_t) * (size_t)str->length);
  b->len += str->length;
  b->data[b->len] = 0;
}

void jc_sb_append_char(int64_t sb, int32_t c) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  sb_reserve(b, 1);
  b->data[b->len++] = (uint16_t)c;
  b->data[b->len] = 0;
}

void jc_sb_append_int(int64_t sb, int32_t v) {
  char buf[32];
  snprintf(buf, sizeof buf, "%d", v);
  sb_append_utf8((jc_sb *)(intptr_t)sb, buf);
}

void jc_sb_append_long(int64_t sb, int64_t v) {
  char buf[32];
  snprintf(buf, sizeof buf, "%lld", (long long)v);
  sb_append_utf8((jc_sb *)(intptr_t)sb, buf);
}

void jc_sb_append_bool(int64_t sb, int32_t v) {
  sb_append_utf8((jc_sb *)(intptr_t)sb, v ? "true" : "false");
}

/* Renders digits[] with the decimal exponent exp10 the way Java's
   Double.toString/Float.toString do: plain form for 1e-3 <= |v| < 1e7,
   scientific form otherwise. */
static void render_java(char *out, size_t n, int neg, char *digits, int nd, int exp10) {
  char body[160];
  int o = 0;
  if (exp10 >= 7 || exp10 < -3) {
    body[o++] = digits[0];
    body[o++] = '.';
    if (nd > 1) {
      for (int i = 1; i < nd; i++) body[o++] = digits[i];
    } else {
      body[o++] = '0';
    }
    body[o++] = 'E';
    o += snprintf(body + o, sizeof body - (size_t)o, "%d", exp10);
  } else if (exp10 >= 0) {
    int point = exp10 + 1;
    if (nd <= point) {
      for (int i = 0; i < nd; i++) body[o++] = digits[i];
      for (int i = nd; i < point; i++) body[o++] = '0';
      body[o++] = '.';
      body[o++] = '0';
    } else {
      for (int i = 0; i < point; i++) body[o++] = digits[i];
      body[o++] = '.';
      for (int i = point; i < nd; i++) body[o++] = digits[i];
    }
  } else {
    body[o++] = '0';
    body[o++] = '.';
    for (int i = 0; i < -exp10 - 1; i++) body[o++] = '0';
    for (int i = 0; i < nd; i++) body[o++] = digits[i];
  }
  body[o] = 0;
  snprintf(out, n, "%s%s", neg ? "-" : "", body);
}

static void format_double(char *out, size_t n, double d) {
  if (isnan(d)) {
    snprintf(out, n, "NaN");
    return;
  }
  if (isinf(d)) {
    snprintf(out, n, d < 0 ? "-Infinity" : "Infinity");
    return;
  }
  if (d == 0) {
    snprintf(out, n, signbit(d) ? "-0.0" : "0.0");
    return;
  }
  int neg = d < 0;
  double abs = neg ? -d : d;
  char sci[64];
  for (int prec = 0; prec <= 17; prec++) {
    snprintf(sci, sizeof sci, "%.*e", prec, abs);
    if (strtod(sci, NULL) == abs) break;
  }
  char digits[64];
  int nd = 0;
  const char *p = sci;
  for (; *p && *p != 'e'; p++) {
    if (*p != '.') digits[nd++] = *p;
  }
  int exp10 = atoi(p + 1);
  while (nd > 1 && digits[nd - 1] == '0') nd--;
  digits[nd] = 0;
  render_java(out, n, neg, digits, nd, exp10);
}

static void format_float(char *out, size_t n, float f) {
  if (isnan(f)) {
    snprintf(out, n, "NaN");
    return;
  }
  if (isinf(f)) {
    snprintf(out, n, f < 0 ? "-Infinity" : "Infinity");
    return;
  }
  if (f == 0) {
    snprintf(out, n, signbit(f) ? "-0.0" : "0.0");
    return;
  }
  int neg = f < 0;
  float abs = neg ? -f : f;
  char sci[64];
  for (int prec = 0; prec <= 9; prec++) {
    snprintf(sci, sizeof sci, "%.*e", prec, (double)abs);
    if (strtof(sci, NULL) == abs) break;
  }
  char digits[64];
  int nd = 0;
  const char *p = sci;
  for (; *p && *p != 'e'; p++) {
    if (*p != '.') digits[nd++] = *p;
  }
  int exp10 = atoi(p + 1);
  while (nd > 1 && digits[nd - 1] == '0') nd--;
  digits[nd] = 0;
  render_java(out, n, neg, digits, nd, exp10);
}

void jc_sb_append_float(int64_t sb, int64_t bits) {
  char buf[64];
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  format_float(buf, sizeof buf, f);
  sb_append_utf8((jc_sb *)(intptr_t)sb, buf);
}

void jc_sb_append_double(int64_t sb, int64_t bits) {
  char buf[64];
  double d;
  memcpy(&d, &bits, 8);
  format_double(buf, sizeof buf, d);
  sb_append_utf8((jc_sb *)(intptr_t)sb, buf);
}

void jc_sb_append_obj(int64_t sb, int64_t o) {
  jc_sb_append_str(sb, jc_obj_toString(o));
}

void jc_sb_reverse(int64_t sb) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  int32_t i = 0, j = b->len - 1;
  while (i < j) {
    uint16_t lo = b->data[i], hi = b->data[j];
    b->data[i] = hi;
    b->data[j] = lo;
    i++;
    j--;
  }
  /* fix surrogate pairs that got split */
  for (i = 0; i < b->len; i++) {
    if (b->data[i] >= 0xD800 && b->data[i] <= 0xDBFF) {
      int32_t k = i + 1;
      while (k < b->len && b->data[k] >= 0xD800 && b->data[k] <= 0xDBFF) k++;
      if (k < b->len && b->data[k] >= 0xDC00 && b->data[k] <= 0xDFFF) {
        uint16_t tmp = b->data[i];
        b->data[i] = b->data[k];
        b->data[k] = tmp;
      }
    }
  }
}

int64_t jc_sb_to_string(int64_t sb) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = g_string;
  s->length = b->len;
  s->chars = b->data;
  return (int64_t)(intptr_t)s;
}

int32_t jc_sb_length(int64_t sb) { return ((jc_sb *)(intptr_t)sb)->len; }

int32_t jc_str_length(int64_t s) {
  if (s == 0) jc_throw_null();
  return ((jc_string *)(intptr_t)s)->length;
}

int32_t jc_str_charAt(int64_t s, int32_t i) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (i < 0 || i >= str->length) jc_throw_aioobe();
  return str->chars[i];
}

int32_t jc_str_hashCode(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (str->hash != 0) return str->hash;
  int32_t h = 0;
  for (int32_t i = 0; i < str->length; i++) h = 31 * h + str->chars[i];
  str->hash = h;
  return h;
}

int32_t jc_str_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_string *x = (jc_string *)(intptr_t)a, *y = (jc_string *)(intptr_t)b;
  if (x->length != y->length) return 0;
  return memcmp(x->chars, y->chars, sizeof(uint16_t) * (size_t)x->length) == 0;
}

int32_t jc_str_isEmpty(int64_t s) { return jc_str_length(s) == 0; }

int64_t jc_str_concat(int64_t a, int64_t b) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, a);
  jc_sb_append_str(sb, b);
  return jc_sb_to_string(sb);
}

int64_t jc_str_substring_from(int64_t s, int32_t begin) {
  jc_string *str = as_str(s);
  return jc_str_substring(s, begin, str->length);
}

int64_t jc_str_substring(int64_t s, int32_t begin, int32_t end) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (begin < 0 || end > str->length || begin > end) jc_throw_aioobe();
  jc_string *r = (jc_string *)GC_MALLOC(sizeof(jc_string));
  r->klass = g_string;
  r->length = end - begin;
  r->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(r->length + 1));
  memcpy(r->chars, str->chars + begin, sizeof(uint16_t) * (size_t)r->length);
  r->chars[r->length] = 0;
  return (int64_t)(intptr_t)r;
}

int64_t jc_str_toString(int64_t s) { return s; }

void jc_noop(void) {}

void jc_unsupported_method(const char *name) {
  char msg[512];
  snprintf(msg, sizeof msg, "%s needs JDK APIs outside the compiled subset", name);
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), msg);
}

static jc_string *as_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

int32_t jc_str_indexOf_char(int64_t s, int32_t ch, int32_t from) {
  jc_string *str = as_str(s);
  if (from < 0) from = 0;
  for (int32_t i = from; i < str->length; i++) {
    if (str->chars[i] == (uint16_t)ch) return i;
  }
  return -1;
}

int32_t jc_str_indexOf_str(int64_t s, int64_t sub, int32_t from) {
  jc_string *a = as_str(s);
  jc_string *b = as_str(sub);
  if (from < 0) from = 0;
  if (b->length == 0) return from <= a->length ? from : a->length;
  for (int32_t i = from; i + b->length <= a->length; i++) {
    int32_t j = 0;
    while (j < b->length && a->chars[i + j] == b->chars[j]) j++;
    if (j == b->length) return i;
  }
  return -1;
}

int64_t jc_str_trim(int64_t s) {
  jc_string *str = as_str(s);
  int32_t begin = 0, end = str->length;
  while (begin < end && str->chars[begin] <= ' ') begin++;
  while (end > begin && str->chars[end - 1] <= ' ') end--;
  return jc_str_substring(s, begin, end);
}

int32_t jc_str_equalsIgnoreCase(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_string *x = (jc_string *)(intptr_t)a;
  jc_string *y = (jc_string *)(intptr_t)b;
  if (x->length != y->length) return 0;
  for (int32_t i = 0; i < x->length; i++) {
    uint32_t ca = x->chars[i], cb = y->chars[i];
    if (ca == cb) continue;
    if (ca < 128 && cb < 128) {
      if (tolower((int)ca) == tolower((int)cb)) continue;
    }
    return 0;
  }
  return 1;
}

int32_t jc_str_startsWith(int64_t s, int64_t prefix, int32_t from) {
  jc_string *a = as_str(s);
  jc_string *b = as_str(prefix);
  if (from < 0 || from + b->length > a->length) return 0;
  for (int32_t i = 0; i < b->length; i++) {
    if (a->chars[from + i] != b->chars[i]) return 0;
  }
  return 1;
}

int32_t jc_str_endsWith(int64_t s, int64_t suffix) {
  jc_string *a = as_str(s);
  jc_string *b = as_str(suffix);
  return jc_str_startsWith(s, suffix, a->length - b->length);
}

int32_t jc_str_compareTo(int64_t a, int64_t b) {
  jc_string *x = as_str(a);
  jc_string *y = as_str(b);
  int32_t n = x->length < y->length ? x->length : y->length;
  for (int32_t i = 0; i < n; i++) {
    if (x->chars[i] != y->chars[i]) return (int32_t)x->chars[i] - (int32_t)y->chars[i];
  }
  return x->length - y->length;
}

int64_t jc_str_replace_char(int64_t s, int32_t oldc, int32_t newc) {
  jc_string *str = as_str(s);
  int64_t r = jc_str_substring(s, 0, str->length);
  jc_string *out = (jc_string *)(intptr_t)r;
  for (int32_t i = 0; i < out->length; i++) {
    if (out->chars[i] == (uint16_t)oldc) out->chars[i] = (uint16_t)newc;
  }
  return r;
}

int64_t jc_str_replace_str(int64_t s, int64_t target, int64_t repl) {
  jc_string *str = as_str(s);
  jc_string *t = as_str(target);
  jc_string *r = as_str(repl);
  int64_t sb = jc_sb_new();
  int32_t i = 0;
  if (t->length == 0) return s;
  while (i < str->length) {
    int32_t j = 0;
    while (j < t->length && i + j < str->length && str->chars[i + j] == t->chars[j]) j++;
    if (j == t->length) {
      for (int32_t k = 0; k < r->length; k++) jc_sb_append_char(sb, r->chars[k]);
      i += t->length;
    } else {
      jc_sb_append_char(sb, str->chars[i]);
      i++;
    }
  }
  return jc_sb_to_string(sb);
}

int64_t jc_str_toLowerCase(int64_t s) {
  jc_string *str = as_str(s);
  int64_t r = jc_str_substring(s, 0, str->length);
  jc_string *out = (jc_string *)(intptr_t)r;
  for (int32_t i = 0; i < out->length; i++) {
    uint32_t c = out->chars[i];
    if (c < 0x110000) out->chars[i] = (uint16_t)towlower((wint_t)c);
  }
  return r;
}

int64_t jc_str_toLowerCase_locale(int64_t s, int64_t loc) { (void)loc; return jc_str_toLowerCase(s); }
int64_t jc_str_toUpperCase_locale(int64_t s, int64_t loc) { (void)loc; return jc_str_toUpperCase(s); }

int64_t jc_locale_root(void) {
  static int64_t v;
  if (!v) v = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Locale"));
  return v;
}

int64_t jc_str_toUpperCase(int64_t s) {
  jc_string *str = as_str(s);
  int64_t r = jc_str_substring(s, 0, str->length);
  jc_string *out = (jc_string *)(intptr_t)r;
  for (int32_t i = 0; i < out->length; i++) {
    uint32_t c = out->chars[i];
    if (c < 0x110000) out->chars[i] = (uint16_t)towupper((wint_t)c);
  }
  return r;
}

/* ----------------------------------------------------------- readers */

static jc_reader *reader_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_reader *r = *(jc_reader **)((char *)(intptr_t)o + 8);
  if (!r) jc_throw_null();
  return r;
}

static void print_utf8(FILE *f, const uint16_t *s, int32_t n);

static int64_t mkstr16(const uint16_t *chars, int32_t n) {
  size_t cap = (size_t)n * 3 + 1;
  char *bytes = (char *)malloc(cap);
  size_t k = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && chars[i + 1] >= 0xDC00 && chars[i + 1] <= 0xDFFF) {
      c = 0x10000 + ((c - 0xD800) << 10) + (chars[i + 1] - 0xDC00);
      i++;
    }
    if (c < 0x80) {
      bytes[k++] = (char)c;
    } else if (c < 0x800) {
      bytes[k++] = (char)(0xC0 | (c >> 6));
      bytes[k++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      bytes[k++] = (char)(0xE0 | (c >> 12));
      bytes[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      bytes[k++] = (char)(0x80 | (c & 0x3F));
    } else {
      bytes[k++] = (char)(0xF0 | (c >> 18));
      bytes[k++] = (char)(0x80 | ((c >> 12) & 0x3F));
      bytes[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      bytes[k++] = (char)(0x80 | (c & 0x3F));
    }
  }
  int64_t out = jc_string_from_utf8(bytes, (int32_t)k);
  free(bytes);
  return out;
}

/* read_utf8_char decodes one code point from a stream reader. */
static int32_t read_utf8_char(jc_reader *r) {
  if (r->pending) {
    int32_t c = r->pending;
    r->pending = 0;
    return c;
  }
  FILE *fp = (FILE *)r->fp;
  jc_io_wait_file(fp);
  int c = fgetc(fp);
  if (c == EOF) return -1;
  if (c < 0x80) return c;
  int extra;
  uint32_t cp;
  if ((c & 0xE0) == 0xC0) {
    extra = 1;
    cp = (uint32_t)c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    extra = 2;
    cp = (uint32_t)c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    extra = 3;
    cp = (uint32_t)c & 0x07;
  } else {
    return 0xFFFD;
  }
  for (int i = 0; i < extra; i++) {
    jc_io_wait_file(fp);
    int d = fgetc(fp);
    if (d == EOF) return 0xFFFD;
    cp = (cp << 6) | ((uint32_t)d & 0x3F);
  }
  if (cp >= 0x10000) {
    cp -= 0x10000;
    r->pending = (int32_t)(0xDC00 + (cp & 0x3FF));
    return (int32_t)(0xD800 + (cp >> 10));
  }
  return (int32_t)cp;
}

void jc_reader_init(int64_t o, int64_t s) {
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->s = as_str(s);
  r->pos = 0;
  r->mark = 0;
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_open_file(int64_t o, int64_t path) {
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->fp = jc_open_file_for_read(path);
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_wrap_stream(int64_t o, int64_t inner) {
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  int32_t len = 0;
  const char *mem = jc_stream_take_remaining(inner, &len);
  if (mem != NULL) {
    /* Memory backed streams (resources, HTTP bodies) become string readers. */
    r->s = (jc_string *)(intptr_t)jc_string_from_utf8(mem, len);
  } else {
    r->fp = jc_stream_file(inner);
  }
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_close(int64_t o) {
  if (o == 0) return;
  jc_reader *r = *(jc_reader **)((char *)(intptr_t)o + 8);
  if (r == NULL) return;
  if (r->fp != NULL) fclose((FILE *)r->fp);
  r->fp = NULL;
}

void jc_reader_wrap(int64_t o, int64_t inner) {
  jc_reader *r = *(jc_reader **)((char *)(intptr_t)inner + 8);
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

int64_t jc_reader_readLine(int64_t o) {
  jc_reader *r = reader_of(o);
  if (r->fp != NULL) {
    int32_t cap = 128, len = 0;
    uint16_t *buf = (uint16_t *)malloc(sizeof(uint16_t) * (size_t)cap);
    int32_t c;
    while ((c = read_utf8_char(r)) >= 0) {
      if (c == '\n') break;
      if (len == cap) {
        cap *= 2;
        buf = (uint16_t *)realloc(buf, sizeof(uint16_t) * (size_t)cap);
      }
      buf[len++] = (uint16_t)c;
    }
    if (c < 0 && len == 0) {
      free(buf);
      return 0;
    }
    if (len > 0 && buf[len - 1] == '\r') len--;
    int64_t out = mkstr16(buf, len);
    free(buf);
    return out;
  }
  if (r->pos >= r->s->length) return 0;
  int32_t start = r->pos;
  while (r->pos < r->s->length) {
    uint16_t c = r->s->chars[r->pos++];
    if (c == '\n') {
      int32_t end = r->pos - 1;
      if (end > start && r->s->chars[end - 1] == '\r') end--;
      return jc_str_substring((int64_t)(intptr_t)r->s, start, end);
    }
    if (c == '\r') {
      if (r->pos < r->s->length && r->s->chars[r->pos] == '\n') r->pos++;
      return jc_str_substring((int64_t)(intptr_t)r->s, start, r->pos - 1);
    }
  }
  return jc_str_substring((int64_t)(intptr_t)r->s, start, r->pos);
}

int32_t jc_reader_read1(int64_t o) {
  jc_reader *r = reader_of(o);
  if (r->fp != NULL) return read_utf8_char(r);
  if (r->pos >= r->s->length) return -1;
  return r->s->chars[r->pos++];
}

int32_t jc_reader_read_arr_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_reader *r = reader_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len == 0) return 0;
  uint16_t *dst = (uint16_t *)a->data;
  if (r->fp != NULL) {
    int32_t n = 0;
    while (n < len) {
      int32_t c = read_utf8_char(r);
      if (c < 0) break;
      dst[off + n++] = (uint16_t)c;
    }
    if (n == 0) return -1;
    return n;
  }
  int32_t avail = r->s->length - r->pos;
  int32_t n = avail < len ? avail : len;
  if (n <= 0) return -1;
  memcpy(dst + off, r->s->chars + r->pos, sizeof(uint16_t) * (size_t)n);
  r->pos += n;
  return n;
}

int32_t jc_reader_read_arr(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return jc_reader_read_arr_range(o, arr, 0, ((jc_array *)(intptr_t)arr)->length);
}

int64_t jc_reader_skip(int64_t o, int64_t n) {
  jc_reader *r = reader_of(o);
  if (n <= 0) return 0;
  if (r->fp != NULL) {
    int64_t done = 0;
    while (done < n && read_utf8_char(r) >= 0) done++;
    return done;
  }
  int32_t avail = r->s->length - r->pos;
  int32_t k = (int64_t)avail < n ? avail : (int32_t)n;
  if (k < 0) k = 0;
  r->pos += k;
  return k;
}

void jc_reader_mark(int64_t o, int32_t readAhead) {
  (void)readAhead;
  reader_of(o)->mark = reader_of(o)->pos;
}

void jc_reader_reset(int64_t o) {
  jc_reader *r = reader_of(o);
  r->pos = r->mark;
}

static jc_writer *writer_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  if (!w) jc_throw_null();
  return w;
}

static void writer_put_str(jc_writer *w, int64_t s) {
  if (w->fp != NULL) {
    jc_string *str = as_str(s);
    print_utf8((FILE *)w->fp, str->chars, str->length);
    fflush((FILE *)w->fp);
    return;
  }
  jc_sb_append_str(w->sb, s);
}

static void writer_put_char(jc_writer *w, int32_t c) {
  if (w->fp != NULL) {
    uint16_t ch = (uint16_t)c;
    print_utf8((FILE *)w->fp, &ch, 1);
    fflush((FILE *)w->fp);
    return;
  }
  jc_sb_append_char(w->sb, c);
}

void jc_writer_init(int64_t o) {
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->sb = jc_sb_new();
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_file_init(int64_t o, int64_t path, int32_t append) {
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->fp = jc_open_file_for_write(path, append);
  w->owned = 1;
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_wrap(int64_t o, int64_t inner) {
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)inner + 8);
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_write_str(int64_t o, int64_t s) { writer_put_str(writer_of(o), s); }
void jc_writer_write_char(int64_t o, int32_t c) { writer_put_char(writer_of(o), c); }

void jc_writer_write_str_range(int64_t o, int64_t s, int32_t off, int32_t len) {
  jc_string *str = as_str(s);
  if (off < 0 || len < 0 || off + len > str->length) jc_throw_aioobe();
  jc_writer *w = writer_of(o);
  if (w->fp != NULL) {
    print_utf8((FILE *)w->fp, str->chars + off, len);
    fflush((FILE *)w->fp);
    return;
  }
  for (int32_t i = 0; i < len; i++) jc_sb_append_char(w->sb, str->chars[off + i]);
}

void jc_writer_write_chars(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  uint16_t *src = (uint16_t *)a->data;
  jc_writer *w = writer_of(o);
  if (w->fp != NULL) {
    print_utf8((FILE *)w->fp, src + off, len);
    fflush((FILE *)w->fp);
    return;
  }
  for (int32_t i = 0; i < len; i++) jc_sb_append_char(w->sb, src[off + i]);
}

void jc_writer_flush(int64_t o) {
  jc_writer *w = writer_of(o);
  if (w->fp != NULL) fflush((FILE *)w->fp);
}

void jc_writer_close(int64_t o) {
  if (o == 0) return;
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  if (w == NULL || w->fp == NULL) return;
  if (w->owned) fclose((FILE *)w->fp);
  w->fp = NULL;
}

int64_t jc_writer_to_string(int64_t o) {
  jc_writer *w = writer_of(o);
  if (w->fp != NULL) return jc_string_from_utf8("", 0);
  return jc_sb_to_string(w->sb);
}

/* ----------------------------------------------------------- iterators */

typedef struct jc_iter {
  int32_t kind; /* 0 = list, 1 = map keys */
  int32_t idx;
  int64_t owner;
} jc_iter;

static jc_iter *iter_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iter *it = *(jc_iter **)((char *)(intptr_t)o + 8);
  if (!it) jc_throw_null();
  return it;
}

static int64_t iter_new(const char *cls, int32_t kind, int64_t owner) {
  jc_class *k = jc_class_for_name(cls);
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = kind;
  it->idx = 0;
  it->owner = owner;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

int64_t jc_list_iterator(int64_t l) {
  if (is_cow_list_obj(l)) return jc_cow_list_iterator(l);
  return iter_new("java/util/Iterator", 0, l);
}

typedef struct JcEntry {
  int64_t key;
  int64_t value;
} JcEntry;

static JcEntry *entry_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(JcEntry **)((char *)(intptr_t)o + 8);
}

static int64_t make_entry(int64_t map, int32_t idx) {
  jc_map *m = (jc_map *)(intptr_t)map;
  JcEntry *e = (JcEntry *)GC_MALLOC(sizeof(JcEntry));
  e->key = m->keys[idx];
  e->value = m->vals[idx];
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Map$Entry"));
  *(JcEntry **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

int64_t jc_map_entrySet(int64_t m) {
  if (is_skipmap_obj(m)) return jc_skipmap_entrySet(m);
  jc_class *k = jc_class_for_name("java/util/Set");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = 2;
  it->idx = 0;
  it->owner = m;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

static int64_t w_entry_getKey(int64_t o) { return entry_of(o)->key; }
static int64_t w_entry_getValue(int64_t o) { return entry_of(o)->value; }
static int64_t w_entry_setValue(int64_t o, int64_t v) {
  int64_t old = entry_of(o)->value;
  entry_of(o)->value = v;
  return old;
}

int64_t jc_map_keySet(int64_t m) {
  if (is_skipmap_obj(m)) return jc_skipmap_keySet(m);
  jc_class *k = jc_class_for_name("java/util/Set");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = 1;
  it->idx = 0;
  it->owner = m;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

int64_t jc_collections_newSetFromMap(int64_t m) {
  if (m == 0) jc_throw_null();
  return jc_map_keySet(m);
}

int32_t jc_set_add(int64_t s, int64_t v) {
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_add(s, v);
  if (is_skipset_obj(s)) return jc_skipset_add(s, v);
  if (is_treeset_obj(s)) return jc_treeset_add(s, v);
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set->kind != 1) return 0;
  int32_t had = jc_map_contains(set->owner, v);
  jc_map_put(set->owner, v, jc_box(g_boolean, 1));
  return had ? 0 : 1;
}

int32_t jc_set_remove(int64_t s, int64_t v) {
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_remove(s, v);
  if (is_skipset_obj(s)) return jc_skipset_remove(s, v);
  if (is_treeset_obj(s)) return jc_treeset_remove(s, v);
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set->kind != 1) return 0;
  int32_t had = jc_map_contains(set->owner, v);
  jc_map_remove(set->owner, v);
  return had;
}

int64_t jc_set_iterator(int64_t s) {
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_iterator(s);
  if (is_skipset_obj(s)) return jc_skipset_iterator(s);
  if (is_treeset_obj(s)) return jc_treeset_iterator(s);
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  return iter_new("java/util/Iterator", set->kind, set->owner);
}

int32_t jc_set_size(int64_t s) {
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_size(s);
  if (is_skipset_obj(s)) return jc_skipset_size(s);
  if (is_treeset_obj(s)) return jc_treeset_size(s);
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set->kind == 1 || set->kind == 2) return jc_map_size(set->owner);
  return 0;
}

static int64_t coll_to_list(int64_t coll);

void jc_hashset_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *m = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)m);
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = 1;
  it->idx = 0;
  it->owner = (int64_t)(intptr_t)m;
  *(jc_iter **)((char *)(intptr_t)o + 8) = it;
}

void jc_hashset_init_cap(int64_t o, int32_t cap) {
  (void)cap;
  jc_hashset_init(o);
}

void jc_hashset_init_coll(int64_t o, int64_t coll) {
  jc_hashset_init(o);
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(coll);
  for (int32_t i = 0; i < l->size; i++) jc_set_add(o, l->elems[i]);
}

void jc_set_addAll(int64_t o, int64_t coll) {
  if (is_cow_set_obj(o)) { jc_cow_set_addAll(o, coll); return; }
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(coll);
  for (int32_t i = 0; i < l->size; i++) jc_set_add(o, l->elems[i]);
}

void jc_set_clear(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_cow_set_obj(o)) { jc_cow_set_clear(o); return; }
  if (is_skipset_obj(o)) { jc_skipset_clear(o); return; }
  if (is_treeset_obj(o)) { jc_map_clear(treeset_map(o)); return; }
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)o + 8);
  jc_map_clear(set->owner);
}

int32_t jc_set_contains(int64_t s, int64_t v) {
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_contains(s, v);
  if (is_skipset_obj(s)) return jc_skipset_contains(s, v);
  if (is_treeset_obj(s)) return jc_treeset_contains(s, v);
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set->kind == 1) return jc_map_contains(set->owner, v);
  return 0;
}

static int64_t make_entry(int64_t map, int32_t idx);

int32_t jc_iter_hasNext(int64_t o) {
  jc_iter *it = iter_of(o);
  if (it->kind == 0) return it->idx < jc_list_size(it->owner);
  return it->idx < jc_map_size(it->owner);
}

int64_t jc_iter_next(int64_t o) {
  jc_iter *it = iter_of(o);
  if (it->kind == 0) {
    return jc_list_get(it->owner, it->idx++);
  }
  if (it->kind == 2) {
    if (it->idx >= jc_map_size(it->owner)) {
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "no more elements");
    }
    return make_entry(it->owner, it->idx++);
  }
  if (it->idx >= jc_map_size(it->owner)) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "no more elements");
  }
  jc_map *m = (jc_map *)(intptr_t)it->owner;
  return m->keys[it->idx++];
}

void jc_iter_remove(int64_t o) { (void)o; }

/* ----------------------------------------------------------- numbers */

int32_t jc_number_int(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0 || strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return (int32_t)jc_bigdec_double_of(o);
  }
  int64_t v = boxed_value(obj);
  if (obj->klass == g_doublebox) return (int32_t)d_of_bits(v);
  if (obj->klass == g_floatbox) {
    float f;
    uint32_t u = (uint32_t)v;
    memcpy(&f, &u, 4);
    return (int32_t)f;
  }
  return (int32_t)v;
}

int64_t jc_number_long(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0 || strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return (int64_t)jc_bigdec_double_of(o);
  }
  int64_t v = boxed_value(obj);
  if (obj->klass == g_doublebox) return (int64_t)d_of_bits(v);
  if (obj->klass == g_floatbox) {
    float f;
    uint32_t u = (uint32_t)v;
    memcpy(&f, &u, 4);
    return (int64_t)f;
  }
  return v;
}

int64_t jc_number_double(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0 || strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return jc_bigdec_double_of(o);
  }
  int64_t v = boxed_value(obj);
  if (obj->klass == g_doublebox) return v;
  if (obj->klass == g_floatbox) {
    float f;
    uint32_t u = (uint32_t)v;
    memcpy(&f, &u, 4);
    return bits_of_d((double)f);
  }
  return bits_of_d((double)v);
}

int64_t jc_number_float(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0 || strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    double dd;
    int64_t bits = jc_bigdec_double_of(o);
    memcpy(&dd, &bits, 8);
    float f = (float)dd;
    uint32_t u;
    memcpy(&u, &f, 4);
    return (int64_t)u;
  }
  int64_t v = boxed_value(obj);
  float f;
  if (obj->klass == g_doublebox) {
    f = (float)d_of_bits(v);
  } else if (obj->klass == g_floatbox) {
    return v;
  } else {
    f = (float)v;
  }
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

static int32_t array_box_class(const char *name) {
  switch (name[1]) {
    case 'Z': return 1;
    case 'B': return 2;
    case 'C': return 3;
    case 'S': return 4;
    case 'I': return 5;
    case 'J': return 6;
    case 'F': return 7;
    case 'D': return 8;
  }
  return 0;
}

int64_t jc_reflect_array_get(int64_t arr, int32_t idx) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (idx < 0 || idx >= a->length) jc_throw_aioobe();
  char *p = a->data + (size_t)idx * (size_t)a->elem_size;
  int32_t box = array_box_class(a->klass->name);
  switch (box) {
    case 1: return jc_box(g_boolean, *((uint8_t *)p) != 0);
    case 2: return jc_box(g_byte, *((int8_t *)p));
    case 3: return jc_box(g_character, *((uint16_t *)p));
    case 4: return jc_box(g_short, *((int16_t *)p));
    case 5: return jc_box(g_integer, *((int32_t *)p));
    case 6: return jc_box(g_long, *((int64_t *)p));
    case 7: {
      uint32_t u = *((uint32_t *)p);
      return jc_box(g_floatbox, (int64_t)u);
    }
    case 8: return jc_box(g_doublebox, *((int64_t *)p));
  }
  return *((int64_t *)p);
}

void jc_reflect_array_set(int64_t arr, int32_t idx, int64_t v) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (idx < 0 || idx >= a->length) jc_throw_aioobe();
  char *p = a->data + (size_t)idx * (size_t)a->elem_size;
  int32_t box = array_box_class(a->klass->name);
  int64_t raw = v == 0 ? 0 : boxed_value((jc_object *)(intptr_t)v);
  switch (box) {
    case 1: *((uint8_t *)p) = raw != 0; break;
    case 2: *((int8_t *)p) = (int8_t)raw; break;
    case 3: *((uint16_t *)p) = (uint16_t)raw; break;
    case 4: *((int16_t *)p) = (int16_t)raw; break;
    case 5: *((int32_t *)p) = (int32_t)raw; break;
    case 6: *((int64_t *)p) = raw; break;
    case 7: *((uint32_t *)p) = (uint32_t)raw; break;
    case 8: *((int64_t *)p) = raw; break;
    default: *((int64_t *)p) = v; break;
  }
}

int32_t jc_modifier_isStatic(int32_t m) { return (m & 0x0008) != 0; }
int32_t jc_modifier_isPublic(int32_t m) { return (m & 0x0001) != 0; }
int32_t jc_modifier_isTransient(int32_t m) { return (m & 0x0080) != 0; }

static void unsupported(const char *what) {
  char buf[160];
  snprintf(buf, sizeof buf, "jc: %s is not supported", what);
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), buf);
}

int64_t jc_unsupported_obj(void) { unsupported("reflection"); return 0; }
int64_t jc_null_obj(void) { return 0; }
int32_t jc_unsupported_int(void) { unsupported("reflection"); return 0; }
void jc_unsupported_void(void) { unsupported("reflection"); }

int64_t jc_class_getComponentType(int64_t k) {
  if (k == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_class *)(intptr_t)k)->component;
}

int64_t jc_class_getSuperclass(int64_t k) {
  if (k == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_class *)(intptr_t)k)->super;
}

int32_t jc_class_isArray(jc_class *k) { return k && k->kind == JC_KIND_ARRAY ? 1 : 0; }

int32_t jc_class_isSealed(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  return (k->flags & 1) != 0;
}

int64_t jc_class_getPermittedSubclasses(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if ((k->flags & 1) == 0) return 0;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, k->permitted_count, 8);
  for (int32_t i = 0; i < k->permitted_count; i++) {
    *(int64_t *)(a->data + (size_t)i * 8) =
        k->permitted[i] == NULL ? 0 : (int64_t)(intptr_t)k->permitted[i];
  }
  return (int64_t)(intptr_t)a;
}

static jc_string *string_alloc(int32_t len) {
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = g_string;
  s->length = len;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  s->chars[len] = 0;
  return s;
}

int64_t jc_str_toCharArray(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), str->length, 2);
  memcpy(a->data, str->chars, sizeof(uint16_t) * (size_t)str->length);
  return (int64_t)(intptr_t)a;
}

void jc_str_init_chars(int64_t s, int64_t arr) {
  jc_string *str = (jc_string *)(intptr_t)s;
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  str->length = a->length;
  str->hash = 0;
  str->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(a->length + 1));
  memcpy(str->chars, a->data, sizeof(uint16_t) * (size_t)a->length);
  str->chars[a->length] = 0;
}

void jc_str_init_chars_range(int64_t s, int64_t arr, int32_t off, int32_t count) {
  jc_string *str = (jc_string *)(intptr_t)s;
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || count < 0 || off + count > a->length) jc_throw_aioobe();
  str->length = count;
  str->hash = 0;
  str->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(count + 1));
  memcpy(str->chars, a->data + (size_t)off * 2, sizeof(uint16_t) * (size_t)count);
  str->chars[count] = 0;
}

void jc_str_init_str(int64_t s, int64_t other) {
  if (other == 0) jc_throw_null();
  jc_string *dst = (jc_string *)(intptr_t)s;
  jc_string *src = (jc_string *)(intptr_t)other;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(src->length + 1));
  memcpy(dst->chars, src->chars, sizeof(uint16_t) * (size_t)src->length);
  dst->chars[src->length] = 0;
}

int64_t jc_string_from_chars_range(int64_t arr, int32_t off, int32_t count) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || count < 0 || off + count > a->length) jc_throw_aioobe();
  int64_t sb = jc_sb_new();
  uint16_t *src = (uint16_t *)a->data;
  for (int32_t i = 0; i < count; i++) jc_sb_append_char(sb, src[off + i]);
  return jc_sb_to_string(sb);
}

int64_t jc_string_from_chars(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_string *s = string_alloc(a->length);
  memcpy(s->chars, a->data, sizeof(uint16_t) * (size_t)a->length);
  return (int64_t)(intptr_t)s;
}

/* ---------------------------------------------------------------- math */

int64_t jc_idiv(int64_t a, int64_t b) {
  if (b == 0) jc_throw_arith();
  if (a == INT32_MIN && b == -1) return INT32_MIN;
  return (int32_t)((int32_t)a / (int32_t)b);
}

int64_t jc_irem(int64_t a, int64_t b) {
  if (b == 0) jc_throw_arith();
  if (a == INT32_MIN && b == -1) return 0;
  return (int32_t)((int32_t)a % (int32_t)b);
}

int64_t jc_ldiv(int64_t a, int64_t b) {
  if (b == 0) jc_throw_arith();
  if (a == INT64_MIN && b == -1) return INT64_MIN;
  return a / b;
}

int64_t jc_lrem(int64_t a, int64_t b) {
  if (b == 0) jc_throw_arith();
  if (a == INT64_MIN && b == -1) return 0;
  return a % b;
}

int64_t jc_f2i(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  if (isnan(f)) return 0;
  if (f <= (float)INT32_MIN) return INT32_MIN;
  if (f >= (float)INT32_MAX) return INT32_MAX;
  return (int32_t)f;
}

int64_t jc_f2l(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  if (isnan(f)) return 0;
  if (f <= (float)INT64_MIN) return INT64_MIN;
  if (f >= (float)INT64_MAX) return INT64_MAX;
  return (int64_t)f;
}

int64_t jc_d2i(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  if (isnan(d)) return 0;
  if (d <= (double)INT32_MIN) return INT32_MIN;
  if (d >= (double)INT32_MAX) return INT32_MAX;
  return (int32_t)d;
}

int64_t jc_d2l(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  if (isnan(d)) return 0;
  if (d <= (double)INT64_MIN) return INT64_MIN;
  if (d >= (double)INT64_MAX) return INT64_MAX;
  return (int64_t)d;
}

/* ---------------------------------------------------------------- output */

int64_t jc_make_args(int32_t argc, char **argv, jc_class *arr_cls) {
  int32_t n = argc > 0 ? argc - 1 : 0;
  jc_array *a = (jc_array *)jc_newarray(arr_cls, n, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) {
    const char *arg = argv[i + 1];
    slots[i] = jc_string_from_utf8(arg, (int32_t)strlen(arg));
  }
  return (int64_t)(intptr_t)a;
}

static int64_t new_printstream(FILE *fp) {
  jc_object *o = (jc_object *)jc_alloc(g_printstream);
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->fp = fp;
  w->owned = 0;
  *(jc_writer **)((char *)o + 8) = w;
  return (int64_t)(intptr_t)o;
}

int64_t jc_system_out(void) {
  static int64_t out;
  if (!out) out = new_printstream(stdout);
  return out;
}

int64_t jc_system_err(void) {
  static int64_t err;
  if (!err) err = new_printstream(stderr);
  return err;
}

static void print_utf8(FILE *f, const uint16_t *s, int32_t n) {
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = s[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
      c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
      i++;
    }
    if (c < 0x80) {
      fputc((int)c, f);
    } else if (c < 0x800) {
      fputc((int)(0xC0 | (c >> 6)), f);
      fputc((int)(0x80 | (c & 0x3F)), f);
    } else if (c < 0x10000) {
      fputc((int)(0xE0 | (c >> 12)), f);
      fputc((int)(0x80 | ((c >> 6) & 0x3F)), f);
      fputc((int)(0x80 | (c & 0x3F)), f);
    } else {
      fputc((int)(0xF0 | (c >> 18)), f);
      fputc((int)(0x80 | ((c >> 12) & 0x3F)), f);
      fputc((int)(0x80 | ((c >> 6) & 0x3F)), f);
      fputc((int)(0x80 | (c & 0x3F)), f);
    }
  }
}

void jc_print_str(int64_t s) {
  if (s == 0) {
    fputs("null", stdout);
    return;
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  print_utf8(stdout, str->chars, str->length);
}

void jc_print_int(int32_t v) { printf("%d", v); }
void jc_print_long(int64_t v) { printf("%lld", (long long)v); }

void jc_print_char(int32_t c) {
  uint16_t u = (uint16_t)c;
  print_utf8(stdout, &u, 1);
}

void jc_print_bool(int32_t v) { fputs(v ? "true" : "false", stdout); }

static void format_double(char *out, size_t n, double d);

void jc_print_float(int64_t bits) {
  char buf[64];
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  format_float(buf, sizeof buf, f);
  fputs(buf, stdout);
}

void jc_print_double(int64_t bits) {
  char buf[64];
  double d;
  memcpy(&d, &bits, 8);
  format_double(buf, sizeof buf, d);
  fputs(buf, stdout);
}

int64_t jc_double_to_string(int64_t bits) {
  char buf[64];
  double d;
  memcpy(&d, &bits, 8);
  format_double(buf, sizeof buf, d);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

int64_t jc_float_to_string(int64_t bits) {
  char buf[64];
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  format_float(buf, sizeof buf, f);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

void jc_print_obj(int64_t o) {
  if (o == 0) {
    fputs("null", stdout);
    return;
  }
  int64_t s = jc_obj_toString(o);
  jc_print_str(s);
}

void jc_println_nl(void) { fputc('\n', stdout); }
void jc_println_str(int64_t s) { jc_print_str(s); fputc('\n', stdout); }
void jc_println_int(int32_t v) { printf("%d\n", v); }
void jc_println_long(int64_t v) { printf("%lld\n", (long long)v); }
void jc_println_char(int32_t c) { jc_print_char(c); fputc('\n', stdout); }
void jc_println_bool(int32_t v) { fputs(v ? "true" : "false", stdout); fputc('\n', stdout); }
void jc_println_float(int64_t b) { jc_print_float(b); fputc('\n', stdout); }
void jc_println_double(int64_t b) { jc_print_double(b); fputc('\n', stdout); }
void jc_println_obj(int64_t o) { jc_print_obj(o); fputc('\n', stdout); }
void jc_print_flush(void) {
  fflush(stdout);
  fflush(stderr);
}

int64_t jc_int_to_string(int32_t v) {
  char buf[32];
  snprintf(buf, sizeof buf, "%d", v);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

static int64_t radix_string(uint64_t v, int base) {
  char buf[72];
  int i = 0;
  if (v == 0) buf[i++] = '0';
  while (v > 0) {
    int d = (int)(v % (uint64_t)base);
    buf[i++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
    v /= (uint64_t)base;
  }
  for (int a = 0, b = i - 1; a < b; a++, b--) {
    char t = buf[a];
    buf[a] = buf[b];
    buf[b] = t;
  }
  return jc_string_from_utf8(buf, i);
}

int64_t jc_int_to_hex(int32_t v) { return radix_string((uint32_t)v, 16); }
int64_t jc_int_to_octal(int32_t v) { return radix_string((uint32_t)v, 8); }
int64_t jc_int_to_binary(int32_t v) { return radix_string((uint32_t)v, 2); }
int64_t jc_long_to_hex(int64_t v) { return radix_string((uint64_t)v, 16); }

int64_t jc_long_to_string(int64_t v) {
  char buf[32];
  snprintf(buf, sizeof buf, "%lld", (long long)v);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

int64_t jc_bool_to_string(int32_t v) {
  return jc_string_from_utf8(v ? "true" : "false", v ? 4 : 5);
}

int64_t jc_char_to_string(int32_t v) {
  uint16_t u = (uint16_t)v;
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = g_string;
  s->length = 1;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * 2);
  s->chars[0] = u;
  s->chars[1] = 0;
  return (int64_t)(intptr_t)s;
}

/* Java rejects empty strings, whitespace and trailing junk; strtol does not. */
static int64_t parse_checked(const char *buf, int32_t radix, int64_t min, int64_t max) {
  char *end = NULL;
  errno = 0;
  long long v = strtoll(buf, &end, radix);
  int bad = buf[0] == 0 || buf[0] == ' ' || buf[0] == '\t' || buf[0] == '\n' || end == buf ||
            *end != 0 || errno == ERANGE || v < min || v > max;
  if (bad) {
    char msg[220];
    snprintf(msg, sizeof msg, "For input string: \"%s\"", buf);
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), msg);
  }
  return (int64_t)v;
}

int32_t jc_string_to_int(int64_t s) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "null");
    return 0;
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  char buf[64];
  int32_t n = str->length < 63 ? str->length : 63;
  for (int32_t i = 0; i < n; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[n] = 0;
  return (int32_t)parse_checked(buf, 10, INT32_MIN, INT32_MAX);
}

static int32_t str_to_c(int64_t s, char *buf, int32_t cap) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t n = str->length < cap - 1 ? str->length : cap - 1;
  for (int32_t i = 0; i < n; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[n] = 0;
  return n;
}

int64_t jc_double_parse(int64_t s) {
  char buf[128];
  str_to_c(s, buf, sizeof buf);
  return bits_of_d(strtod(buf, NULL));
}

int64_t jc_float_parse(int64_t s) {
  char buf[128];
  str_to_c(s, buf, sizeof buf);
  float f = strtof(buf, NULL);
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

int64_t jc_double_valueOf_str(int64_t s) { return jc_box(g_doublebox, jc_double_parse(s)); }
int64_t jc_float_valueOf_str(int64_t s) { return jc_box(g_floatbox, jc_float_parse(s)); }
int64_t jc_int_valueOf_str(int64_t s) { return jc_box(g_integer, jc_string_to_int(s)); }
int64_t jc_long_valueOf_str(int64_t s) { return jc_box(g_long, jc_string_to_long(s)); }

int32_t jc_string_to_int_radix(int64_t s, int32_t radix) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  char buf[64];
  int32_t n = str->length < 63 ? str->length : 63;
  for (int32_t i = 0; i < n; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[n] = 0;
  if (radix < 2 || radix > 36) {
    char rmsg[96];
    if (radix > 36) {
      snprintf(rmsg, sizeof rmsg, "radix %d greater than Character.MAX_RADIX", radix);
    } else {
      snprintf(rmsg, sizeof rmsg, "radix %d less than Character.MIN_RADIX", radix);
    }
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), rmsg);
  }
  return (int32_t)parse_checked(buf, radix, INT32_MIN, INT32_MAX);
}

int64_t jc_string_to_long_radix(int64_t s, int32_t radix) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "null");
    return 0;
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  char buf[64];
  int32_t n = str->length < 63 ? str->length : 63;
  for (int32_t i = 0; i < n; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[n] = 0;
  if (radix < 2 || radix > 36) {
    char rmsg[96];
    if (radix > 36) {
      snprintf(rmsg, sizeof rmsg, "radix %d greater than Character.MAX_RADIX", radix);
    } else {
      snprintf(rmsg, sizeof rmsg, "radix %d less than Character.MIN_RADIX", radix);
    }
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), rmsg);
  }
  return parse_checked(buf, radix, INT64_MIN, INT64_MAX);
}

int64_t jc_string_to_long(int64_t s) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "null");
    return 0;
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  char buf[64];
  int32_t n = str->length < 63 ? str->length : 63;
  for (int32_t i = 0; i < n; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[n] = 0;
  return parse_checked(buf, 10, INT64_MIN, INT64_MAX);
}

int64_t jc_system_nanoTime(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int64_t jc_system_currentTimeMillis(void) {
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (int64_t)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

int32_t jc_math_abs_i(int32_t v) { return v < 0 ? -v : v; }
int64_t jc_math_abs_l(int64_t v) { return v < 0 ? -v : v; }
int32_t jc_math_min_i(int32_t a, int32_t b) { return a < b ? a : b; }
int32_t jc_math_max_i(int32_t a, int32_t b) { return a > b ? a : b; }
int64_t jc_math_min_l(int64_t a, int64_t b) { return a < b ? a : b; }
int64_t jc_math_max_l(int64_t a, int64_t b) { return a > b ? a : b; }

int32_t jc_double_isnan(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  return isnan(d) ? 1 : 0;
}

int32_t jc_double_isinfinite(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  return isinf(d) ? 1 : 0;
}

int32_t jc_float_isnan(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  return isnan(f) ? 1 : 0;
}

static double d_of_bits(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  return d;
}

static int64_t bits_of_d(double d) {
  int64_t out;
  memcpy(&out, &d, 8);
  return out;
}

#define JC_MATH1(name, expr) \
  int64_t jc_math_##name(int64_t bits) { double d = d_of_bits(bits); return bits_of_d(expr); }
#define JC_MATH2(name, expr) \
  int64_t jc_math_##name(int64_t a, int64_t b) { double x = d_of_bits(a), y = d_of_bits(b); return bits_of_d(expr); }

JC_MATH1(sqrt, sqrt(d))
JC_MATH1(sin, sin(d))
JC_MATH1(cos, cos(d))
JC_MATH1(tan, tan(d))
JC_MATH1(asin, asin(d))
JC_MATH1(acos, acos(d))
JC_MATH1(atan, atan(d))
JC_MATH1(exp, exp(d))
JC_MATH1(log, log(d))
JC_MATH1(log10, log10(d))
JC_MATH1(log1p, log1p(d))
JC_MATH1(expm1, expm1(d))
JC_MATH2(ieeeremainder, remainder(x, y))
JC_MATH1(cbrt, cbrt(d))
JC_MATH1(floor, floor(d))
JC_MATH1(ceil, ceil(d))
JC_MATH1(rint, rint(d))
JC_MATH1(toRadians, d * (3.14159265358979323846 / 180.0))
JC_MATH1(toDegrees, d * (180.0 / 3.14159265358979323846))
JC_MATH1(absd, fabs(d))
JC_MATH1(ulp, nextafter(fabs(d), INFINITY) - fabs(d))
JC_MATH1(signum, d > 0 ? 1.0 : (d < 0 ? -1.0 : d))
int64_t jc_math_absf(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  f = fabsf(f);
  memcpy(&u, &f, 4);
  return (int64_t)u;
}
JC_MATH2(pow, pow(x, y))
JC_MATH2(atan2, atan2(x, y))
JC_MATH2(hypot, hypot(x, y))
JC_MATH2(copysign, copysign(x, y))

int32_t jc_double_isfinite(int64_t bits) {
  double d = d_of_bits(bits);
  return isfinite(d) ? 1 : 0;
}

int64_t jc_int_bits_to_float(int32_t bits) { return (int64_t)(uint32_t)bits; }
int32_t jc_float_bits(int64_t bits) { return (int32_t)(uint32_t)bits; }
int64_t jc_double_bits(int64_t bits) { return bits; }

int32_t jc_float_isinfinite(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  return isinf(f) ? 1 : 0;
}

int32_t jc_float_compare(int64_t abits, int64_t bbits) {
  float a, b;
  uint32_t ua = (uint32_t)abits, ub = (uint32_t)bbits;
  memcpy(&a, &ua, 4);
  memcpy(&b, &ub, 4);
  if (a < b) return -1;
  if (a > b) return 1;
  int32_t ia = (int32_t)(ua & 0x7fffffff), ib = (int32_t)(ub & 0x7fffffff);
  if (ia == ib) return 0;
  if (isnan(a)) return isnan(b) ? (ia < ib ? -1 : 1) : 1;
  return -1;
}

int32_t jc_double_compare(int64_t abits, int64_t bbits) {
  double a = d_of_bits(abits), b = d_of_bits(bbits);
  if (a < b) return -1;
  if (a > b) return 1;
  uint64_t ua = (uint64_t)abits & 0x7fffffffffffffffULL;
  uint64_t ub = (uint64_t)bbits & 0x7fffffffffffffffULL;
  if (ua == ub) return 0;
  if (isnan(a)) return isnan(b) ? (ua < ub ? -1 : 1) : 1;
  return -1;
}

int32_t jc_float_isfinite(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  return isfinite(f) ? 1 : 0;
}

int64_t jc_math_max_d(int64_t a, int64_t b) {
  double x = d_of_bits(a), y = d_of_bits(b);
  if (isnan(x)) return a;
  if (isnan(y)) return b;
  return x >= y ? a : b;
}

int64_t jc_math_min_d(int64_t a, int64_t b) {
  double x = d_of_bits(a), y = d_of_bits(b);
  if (isnan(x)) return a;
  if (isnan(y)) return b;
  return x <= y ? a : b;
}

int64_t jc_math_max_f(int64_t a, int64_t b) {
  float x, y;
  uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
  memcpy(&x, &ua, 4);
  memcpy(&y, &ub, 4);
  if (isnan(x)) return a;
  if (isnan(y)) return b;
  return x >= y ? a : b;
}

int64_t jc_math_min_f(int64_t a, int64_t b) {
  float x, y;
  uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
  memcpy(&x, &ua, 4);
  memcpy(&y, &ub, 4);
  if (isnan(x)) return a;
  if (isnan(y)) return b;
  return x <= y ? a : b;
}

int64_t jc_math_round_d(int64_t bits) { return (int64_t)floor(d_of_bits(bits) + 0.5); }

int32_t jc_math_round_f(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  return (int32_t)floorf(f + 0.5f);
}

int32_t jc_class_isInstance(jc_class *k, int64_t o) { return jc_instanceof(o, k); }

int32_t jc_class_isAssignableFrom(jc_class *k, jc_class *sub) {
  if (!k || !sub) return 0;
  if (k == sub) return 1;
  if (strcmp(k->name, "java/lang/Object") == 0) return 1;
  for (jc_class *c = sub; c; c = c->super) {
    if (c == k) return 1;
    for (int32_t i = 0; i < c->iface_count; i++) {
      if (c->ifaces[i].iface == k) return 1;
    }
  }
  return 0;
}

int64_t jc_class_getName(jc_class *k) {
  if (!k) jc_throw_null();
  const char *n = k->name;
  char buf[256];
  size_t i = 0;
  for (; n[i] && i < sizeof buf - 1; i++) buf[i] = n[i] == '/' ? '.' : n[i];
  buf[i] = 0;
  return jc_string_from_utf8(buf, (int32_t)i);
}

int64_t jc_throwable_to_string(int64_t o) {
  if (o == 0) return jc_string_from_utf8("null", 4);
  jc_throwable *t = (jc_throwable *)(intptr_t)o;
  const char *n = t->klass ? t->klass->name : "?";
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8(n, (int32_t)strlen(n)));
  if (t->message) {
    jc_sb_append_str(sb, jc_string_from_utf8(": ", 2));
    jc_sb_append_str(sb, (int64_t)(intptr_t)t->message);
  }
  return jc_sb_to_string(sb);
}

/* ---------------------------------------------------------------- Object */

int32_t jc_obj_hashCode(int64_t o) {
  if (o == 0) return 0;
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (g_string && obj->klass == g_string) return jc_str_hashCode(o);
  if (is_boxed(obj->klass)) return jc_box_hashCode(o);
  return (int32_t)((uint64_t)o >> 4);
}

int32_t jc_obj_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_object *x = (jc_object *)(intptr_t)a;
  jc_object *y = (jc_object *)(intptr_t)b;
  if (x->klass == g_string && y->klass == g_string) return jc_str_equals(a, b);
  if (is_boxed(x->klass) && x->klass == y->klass) return jc_box_equals(a, b);
  return 0;
}

static const char *class_simple_name(jc_class *k) {
  const char *n = k->name;
  const char *slash = strrchr(n, '/');
  return slash ? slash + 1 : n;
}

static int64_t boxed_value(jc_object *obj) {
  int64_t v;
  memcpy(&v, (char *)obj + 8, 8);
  return v;
}

static int is_boxed(jc_class *k) {
  return k && (k == g_integer || k == g_long || k == g_short || k == g_byte ||
               k == g_floatbox || k == g_doublebox || k == g_boolean || k == g_character);
}

static int32_t switch_number_int(jc_class *k, int64_t raw, int32_t *out) {
  if (k == g_integer || k == g_long) {
    *out = (int32_t)raw;
    return 1;
  }
  if (k == g_short) {
    *out = (int32_t)(int16_t)raw;
    return 1;
  }
  if (k == g_byte) {
    *out = (int32_t)(int8_t)raw;
    return 1;
  }
  if (k == g_character) {
    *out = (int32_t)(uint16_t)raw;
    return 1;
  }
  if (k == g_floatbox) {
    float f;
    uint32_t u = (uint32_t)raw;
    memcpy(&f, &u, 4);
    if (isnan(f)) *out = 0;
    else if (f >= 2147483647.0f) *out = INT32_MAX;
    else if (f <= -2147483648.0f) *out = INT32_MIN;
    else *out = (int32_t)f;
    return 1;
  }
  if (k == g_doublebox) {
    double d;
    memcpy(&d, &raw, 8);
    if (isnan(d)) *out = 0;
    else if (d >= 2147483647.0) *out = INT32_MAX;
    else if (d <= -2147483648.0) *out = INT32_MIN;
    else *out = (int32_t)d;
    return 1;
  }
  return 0;
}

static int32_t switch_check_restart(int32_t restart, int32_t count) {
  if (restart < 0 || restart > count) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"),
                   "Index out of bounds");
    return 0;
  }
  return 1;
}

int32_t jc_switch_type(int64_t target, int32_t restart, const jc_switch_label *labels,
                       int32_t count) {
  if (!switch_check_restart(restart, count)) return -1;
  if (target == 0) return -1;
  jc_object *obj = (jc_object *)(intptr_t)target;
  for (int32_t i = restart; i < count; i++) {
    const jc_switch_label *l = &labels[i];
    if (l->kind == 0) {
      if (jc_instanceof(target, (jc_class *)l->ptr)) return i;
    } else if (l->kind == 1) {
      if (obj->klass == g_string) {
        int64_t s = *(const int64_t *)l->ptr;
        if (jc_str_equals(target, s)) return i;
      }
    } else if (l->kind == 2) {
      int32_t v;
      if (switch_number_int(obj->klass, boxed_value(obj), &v) && v == l->intval) return i;
    }
  }
  return count;
}

int32_t jc_switch_enum(int64_t target, int32_t restart, const jc_switch_label *labels,
                       int32_t count) {
  if (!switch_check_restart(restart, count)) return -1;
  if (target == 0) return -1;
  for (int32_t i = restart; i < count; i++) {
    const jc_switch_label *l = &labels[i];
    if (l->kind == 0) {
      if (jc_instanceof(target, (jc_class *)l->ptr)) return i;
    } else if (l->kind == 1) {
      int64_t name = jc_enum_name(target);
      int64_t s = *(const int64_t *)l->ptr;
      if (jc_str_equals(name, s)) return i;
    }
  }
  return count;
}

static int64_t box_to_string(jc_object *obj) {
  int64_t v = boxed_value(obj);
  jc_class *k = obj->klass;
  if (k == g_integer) return jc_int_to_string((int32_t)v);
  if (k == g_long) return jc_long_to_string(v);
  if (k == g_short || k == g_byte) return jc_int_to_string((int32_t)(int16_t)v);
  if (k == g_boolean) return jc_bool_to_string(v != 0);
  if (k == g_character) return jc_char_to_string((int32_t)v);
  char buf[64];
  if (k == g_doublebox) {
    double d;
    memcpy(&d, &v, 8);
    format_double(buf, sizeof buf, d);
  } else {
    float f;
    uint32_t u = (uint32_t)v;
    memcpy(&f, &u, 4);
    format_float(buf, sizeof buf, f);
  }
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

int64_t jc_obj_toString(int64_t o) {
  if (o == 0) return jc_string_from_utf8("null", 4);
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (g_string && obj->klass == g_string) return o;
  if (is_boxed(obj->klass)) return box_to_string(obj);
  if (g_enum && obj->klass->super == g_enum) return jc_enum_name(o);
  if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) return jc_big_to_string_of(o);
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) return jc_bigdec_to_string_of(o);
  if (strcmp(obj->klass->name, "java/lang/StringBuilder") == 0 ||
      strcmp(obj->klass->name, "java/lang/StringBuffer") == 0) return jc_sb_to_string_of(o);
  if (strcmp(obj->klass->name, "java/io/StringWriter") == 0) return jc_writer_to_string_of(o);
  if (strcmp(obj->klass->name, "java/util/ArrayList") == 0 ||
      strcmp(obj->klass->name, "java/util/LinkedList") == 0 ||
      strcmp(obj->klass->name, "java/util/ArrayDeque") == 0) return jc_list_to_string(o);
  if (strcmp(obj->klass->name, "java/util/HashMap") == 0 ||
      strcmp(obj->klass->name, "java/util/LinkedHashMap") == 0 ||
      strcmp(obj->klass->name, "java/util/IdentityHashMap") == 0) return jc_map_to_string(o);
  if (strcmp(obj->klass->name, "java/util/Set") == 0) return jc_set_to_string(o);
  if (strcmp(obj->klass->name, "java/util/TreeMap") == 0) return jc_map_to_string(o);
  if (strcmp(obj->klass->name, "java/util/TreeSet") == 0) return jc_treeset_to_string(o);
  if (strcmp(obj->klass->name, "java/util/PriorityQueue") == 0) return jc_pq_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/CopyOnWriteArrayList") == 0) return jc_cow_list_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/CopyOnWriteArraySet") == 0) return jc_cow_set_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/ConcurrentSkipListMap") == 0) return jc_skipmap_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/ConcurrentSkipListSet") == 0) return jc_skipset_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/LinkedTransferQueue") == 0) return jc_ltq_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/DelayQueue") == 0) return jc_delay_to_string(o);
  if (strcmp(obj->klass->name, "java/util/Optional") == 0) return jc_optional_toString(o);
  if (strcmp(obj->klass->name, "java/time/LocalDate") == 0) return jc_localdate_toString(o);
  if (strcmp(obj->klass->name, "java/time/LocalTime") == 0) return jc_localtime_toString(o);
  if (strcmp(obj->klass->name, "java/time/LocalDateTime") == 0) return jc_localdatetime_toString(o);
  if (strcmp(obj->klass->name, "java/time/Instant") == 0) return jc_instant_toString(o);
  if (strcmp(obj->klass->name, "java/time/Duration") == 0) return jc_duration_toString(o);
  if (strcmp(obj->klass->name, "java/time/Period") == 0) return jc_period_toString(o);
  if (strcmp(obj->klass->name, "java/time/YearMonth") == 0) return jc_yearmonth_toString(o);
  if (strcmp(obj->klass->name, "java/time/MonthDay") == 0) return jc_monthday_toString(o);
  if (strcmp(obj->klass->name, "java/time/ZonedDateTime") == 0) return jc_zoned_toString(o);
  if (strcmp(obj->klass->name, "java/time/ZoneId") == 0 ||
      strcmp(obj->klass->name, "java/time/ZoneOffset") == 0) {
    return jc_zone_get_id(o);
  }
  if (strcmp(obj->klass->name, "java/nio/file/Path") == 0) return jc_path_toString(o);
  if (strcmp(obj->klass->name, "java/time/Month") == 0) return jc_month_name(o);
  if (strcmp(obj->klass->name, "java/time/DayOfWeek") == 0) return jc_dow_name(o);
  // vtable slot 0 is reserved for toString.
  if (obj->klass->vtable_len > 0 && obj->klass->vtable && obj->klass->vtable[0]) {
    int64_t (*fn)(int64_t) = (int64_t (*)(int64_t))obj->klass->vtable[0];
    return fn(o);
  }
  char buf[256];
  snprintf(buf, sizeof buf, "%s@%x", class_simple_name(obj->klass), jc_obj_hashCode(o));
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

int64_t jc_obj_class(int64_t o) {
  if (o == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_object *)(intptr_t)o)->klass;
}

/* ---------------------------------------------------------------- arrays util */

int64_t jc_obj_clone(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (obj->klass->kind == JC_KIND_ARRAY) {
    jc_array *src = (jc_array *)obj;
    jc_array *dst = (jc_array *)jc_newarray(src->klass, src->length, src->elem_size);
    memcpy(dst->data, src->data, (size_t)src->length * (size_t)src->elem_size);
    return (int64_t)(intptr_t)dst;
  }
  jc_object *dst = (jc_object *)jc_alloc(obj->klass);
  memcpy((char *)dst + 8, (char *)obj + 8, (size_t)obj->klass->size - 8);
  return (int64_t)(intptr_t)dst;
}

void jc_arraycopy(int64_t src, int32_t src_pos, int64_t dst, int32_t dst_pos, int32_t len) {
  if (src == 0 || dst == 0) jc_throw_null();
  jc_array *s = (jc_array *)(intptr_t)src;
  jc_array *d = (jc_array *)(intptr_t)dst;
  if (src_pos < 0 || dst_pos < 0 || len < 0 || src_pos + len > s->length || dst_pos + len > d->length) {
    jc_throw_aioobe();
  }
  if (len == 0) return;
  int32_t elem = s->elem_size < d->elem_size ? s->elem_size : d->elem_size;
  memmove(d->data + (size_t)dst_pos * (size_t)elem, s->data + (size_t)src_pos * (size_t)elem,
          (size_t)len * (size_t)elem);
}

typedef int64_t (*jc_cmp_fn)(int64_t, int64_t);

static jc_array *sort_range(int64_t a, int32_t from, int32_t to) {
  if (a == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (from < 0 || to > arr->length || from > to || from > arr->length) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "fromIndex out of range");
  }
  return arr;
}

void jc_arrays_sort_obj(int64_t a, int32_t from, int32_t to, jc_class *comparable) {
  jc_array *arr = sort_range(a, from, to);
  int32_t n = to - from;
  if (n < 2) return;
  int64_t *v = (int64_t *)arr->data + from;
  int64_t *tmp = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  jc_class *lastk = NULL;
  jc_cmp_fn lastfn = NULL;
  for (int32_t width = 1; width < n; width *= 2) {
    for (int32_t i = 0; i < n; i += 2 * width) {
      int32_t mid = i + width < n ? i + width : n;
      int32_t end = i + 2 * width < n ? i + 2 * width : n;
      int32_t l = i, r = mid, k = i;
      while (l < mid && r < end) {
        int64_t cur = v[l];
        if (cur == 0) jc_throw_null();
        jc_class *kk = ((jc_object *)(intptr_t)cur)->klass;
        jc_cmp_fn fn;
        if (kk == lastk) {
          fn = lastfn;
        } else {
          fn = (jc_cmp_fn)jc_itab_lookup(kk, comparable, "compareTo", "(Ljava/lang/Object;)I");
          lastk = kk;
          lastfn = fn;
        }
        if (fn(cur, v[r]) <= 0) {
          tmp[k++] = v[l++];
        } else {
          tmp[k++] = v[r++];
        }
      }
      while (l < mid) tmp[k++] = v[l++];
      while (r < end) tmp[k++] = v[r++];
    }
    memcpy(v, tmp, sizeof(int64_t) * (size_t)n);
  }
}

static void sort_cmp(int64_t a, int32_t from, int32_t to, int64_t cmp) {
  jc_array *arr = sort_range(a, from, to);
  int32_t n = to - from;
  if (n < 2) return;
  if (cmp == 0) jc_throw_null();
  jc_class *ciface = jc_class_for_name("java/util/Comparator");
  void *fn = jc_itab_lookup(jc_class_of(cmp), ciface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  int64_t *v = (int64_t *)arr->data + from;
  int64_t *tmp = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t width = 1; width < n; width *= 2) {
    for (int32_t i = 0; i < n; i += 2 * width) {
      int32_t mid = i + width < n ? i + width : n;
      int32_t end = i + 2 * width < n ? i + 2 * width : n;
      int32_t l = i, r = mid, k = i;
      while (l < mid && r < end) {
        int32_t c = ((int32_t (*)(int64_t, int64_t, int64_t))fn)(cmp, v[l], v[r]);
        if (c <= 0) {
          tmp[k++] = v[l++];
        } else {
          tmp[k++] = v[r++];
        }
      }
      while (l < mid) tmp[k++] = v[l++];
      while (r < end) tmp[k++] = v[r++];
    }
    memcpy(v, tmp, sizeof(int64_t) * (size_t)n);
  }
}

void jc_arrays_sort_obj_cmp(int64_t a, int32_t from, int32_t to, int64_t cmp) {
  sort_cmp(a, from, to, cmp);
}

void jc_arrays_sort_obj_cmp_all(int64_t a, int64_t cmp) {
  if (a == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)a;
  sort_cmp(a, 0, arr->length, cmp);
}

void jc_arrays_sort_obj_all(int64_t a, jc_class *comparable) {
  if (a == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)a;
  jc_arrays_sort_obj(a, 0, arr->length, comparable);
}

#define JC_SORT_PRIM(name, type) \
  void jc_arrays_sort_##name(int64_t a) { \
    if (a == 0) jc_throw_null(); \
    jc_array *arr = (jc_array *)(intptr_t)a; \
    type *v = (type *)arr->data; \
    for (int32_t i = 1; i < arr->length; i++) { \
      type key = v[i]; \
      int32_t j = i - 1; \
      while (j >= 0 && v[j] > key) { v[j + 1] = v[j]; j--; } \
      v[j + 1] = key; \
    } \
  }

JC_SORT_PRIM(int, int32_t)
JC_SORT_PRIM(long, int64_t)
JC_SORT_PRIM(char, uint16_t)
JC_SORT_PRIM(byte, int8_t)
JC_SORT_PRIM(short, int16_t)
JC_SORT_PRIM(float, float)
JC_SORT_PRIM(double, double)

void jc_arrays_fill(void *a, int64_t v, int32_t kind) {
  if (a == NULL) jc_throw_null();
  jc_array *arr = (jc_array *)a;
  char *p = arr->data;
  for (int32_t i = 0; i < arr->length; i++, p += arr->elem_size) {
    switch (kind) {
      case JC_EL_BOOLEAN: *(uint8_t *)p = (uint8_t)(v != 0); break;
      case JC_EL_BYTE: *(int8_t *)p = (int8_t)v; break;
      case JC_EL_CHAR: *(uint16_t *)p = (uint16_t)v; break;
      case JC_EL_SHORT: *(int16_t *)p = (int16_t)v; break;
      case JC_EL_INT: *(int32_t *)p = (int32_t)v; break;
      case JC_EL_LONG: *(int64_t *)p = v; break;
      case JC_EL_REF: *(int64_t *)p = v; break;
      case JC_EL_FLOAT: *(uint32_t *)p = (uint32_t)v; break;
      case JC_EL_DOUBLE: *(int64_t *)p = v; break;
    }
  }
}

/* ---------------------------------------------------------------- lists */

static void list_grow(jc_list *l, int32_t need) {
  if (l->size + need <= l->cap) return;
  int32_t cap = l->cap ? l->cap * 2 : 8;
  while (cap < l->size + need) cap *= 2;
  int64_t *elems = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  if (l->size) memcpy(elems, l->elems, sizeof(int64_t) * (size_t)l->size);
  l->elems = elems;
  l->cap = cap;
}

void jc_list_init(int64_t li) {
  if (li == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)li;
  l->size = 0;
  l->cap = 0;
  l->elems = NULL;
}

void jc_list_init_cap(int64_t li, int32_t cap) {
  jc_list_init(li);
  if (cap > 0) list_grow((jc_list *)(intptr_t)li, cap);
}

void jc_list_ensure(int64_t li, int32_t cap) {
  if (li == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)li;
  if (cap > l->cap) list_grow(l, cap - l->size);
}

int32_t jc_list_addAll(int64_t li, int64_t other) {
  if (li == 0 || other == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_addAll(li, other);
  jc_object *o = (jc_object *)(intptr_t)other;
  if (o->klass != g_list_class) {
    jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "not an ArrayList");
  }
  jc_list *src = (jc_list *)(intptr_t)other;
  jc_list *dst = (jc_list *)(intptr_t)li;
  if (src->size > 0) {
    list_grow(dst, src->size);
    memcpy(dst->elems + dst->size, src->elems, sizeof(int64_t) * (size_t)src->size);
    dst->size += src->size;
  }
  return src->size > 0 ? 1 : 0;
}

int32_t jc_list_add(int64_t li, int64_t v) {
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_add(li, v);
  jc_list *l = (jc_list *)(intptr_t)li;
  list_grow(l, 1);
  l->elems[l->size++] = v;
  return 1;
}

int32_t jc_list_size(int64_t li) {
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_size(li);
  return ((jc_list *)(intptr_t)li)->size;
}

int64_t jc_list_get(int64_t li, int32_t i) {
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_get(li, i);
  jc_list *l = (jc_list *)(intptr_t)li;
  if (i < 0 || i >= l->size) jc_throw_aioobe();
  return l->elems[i];
}

int64_t jc_list_to_array(int64_t li, int64_t arr) {
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_to_array(li, arr);
  jc_list *l = (jc_list *)(intptr_t)li;
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    if (a->length >= l->size) {
      memcpy(a->data, l->elems, sizeof(int64_t) * (size_t)l->size);
      if (a->length > l->size) ((int64_t *)a->data)[l->size] = 0;
      return arr;
    }
  }
  jc_class *k = arr != 0 ? ((jc_array *)(intptr_t)arr)->klass : jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(k, l->size, 8);
  memcpy(a->data, l->elems, sizeof(int64_t) * (size_t)l->size);
  return (int64_t)(intptr_t)a;
}

/* ---------------------------------------------------------------- maps */

static int32_t is_tree_map(int64_t o);
int64_t jc_tree_put(int64_t o, int64_t k, int64_t v);
static int32_t key_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_object *x = (jc_object *)(intptr_t)a;
  jc_object *y = (jc_object *)(intptr_t)b;
  if (x->klass == g_string && y->klass == g_string) return jc_str_equals(a, b);
  if (is_boxed(x->klass) && x->klass == y->klass) return jc_box_equals(a, b);
  return 0;
}

static uint32_t map_hash(int64_t k) {
  uint32_t h;
  if (k == 0) {
    h = 0;
  } else {
    jc_object *o = (jc_object *)(intptr_t)k;
    if (o->klass == g_string) {
      h = (uint32_t)jc_str_hashCode(k);
    } else if (is_boxed(o->klass)) {
      h = (uint32_t)jc_box_hashCode(k);
    } else {
      h = (uint32_t)((uint64_t)k >> 4);
    }
  }
  h ^= h >> 16;
  h *= 0x7feb352du;
  h ^= h >> 15;
  h *= 0x846ca68bu;
  h ^= h >> 16;
  return h;
}

/* map_index_rebuild recomputes the hash index after an insertion or removal. */
static void map_index_rebuild(jc_map *m) {
  int32_t cap = 16;
  while (cap < (m->size + 1) * 2) cap <<= 1;
  int32_t *idx = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)cap);
  uint32_t mask = (uint32_t)cap - 1;
  for (int32_t i = 0; i < m->size; i++) {
    uint32_t h = map_hash(m->keys[i]) & mask;
    while (idx[h] != 0) h = (h + 1) & mask;
    idx[h] = i + 1;
  }
  m->idx = idx;
  m->idxcap = cap;
}

static int32_t map_find(jc_map *m, int64_t k) {
  if (m->idxcap == 0) return -1;
  uint32_t mask = (uint32_t)m->idxcap - 1;
  uint32_t h = map_hash(k) & mask;
  while (m->idx[h] != 0) {
    int32_t i = m->idx[h] - 1;
    if (key_equals(m->keys[i], k)) return i;
    h = (h + 1) & mask;
  }
  return -1;
}

void jc_map_init(int64_t m) {}
void jc_map_init_cap(int64_t m, int32_t cap) { (void)m; (void)cap; }

static void map_grow(jc_map *m) {
  int32_t cap = m->cap ? m->cap * 2 : 8;
  int64_t *keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  if (m->size) {
    memcpy(keys, m->keys, sizeof(int64_t) * (size_t)m->size);
    memcpy(vals, m->vals, sizeof(int64_t) * (size_t)m->size);
  }
  m->keys = keys;
  m->vals = vals;
  m->cap = cap;
}

int64_t jc_map_put(int64_t mi, int64_t k, int64_t v) {
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) return jc_skipmap_put(mi, k, v);
  if (is_tree_map(mi)) return jc_tree_put(mi, k, v);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i >= 0) {
    int64_t old = m->vals[i];
    m->vals[i] = v;
    return old;
  }
  if (m->size == m->cap) map_grow(m);
  m->keys[m->size] = k;
  m->vals[m->size] = v;
  m->size++;
  if (m->idxcap == 0 || m->size * 2 > m->idxcap) {
    map_index_rebuild(m);
  } else {
    uint32_t mask = (uint32_t)m->idxcap - 1;
    uint32_t h = map_hash(k) & mask;
    while (m->idx[h] != 0) h = (h + 1) & mask;
    m->idx[h] = m->size;
  }
  return 0;
}

int64_t jc_map_get(int64_t mi, int64_t k) {
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) return jc_skipmap_get(mi, k);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  return i >= 0 ? m->vals[i] : 0;
}

int32_t jc_map_contains(int64_t mi, int64_t k) {
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) return jc_skipmap_contains(mi, k);
  return map_find((jc_map *)(intptr_t)mi, k) >= 0 ? 1 : 0;
}

int64_t jc_map_remove(int64_t mi, int64_t k) {
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) return jc_skipmap_remove(mi, k);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i < 0) return 0;
  int64_t old = m->vals[i];
  m->size--;
  if (i < m->size) {
    memmove(m->keys + i, m->keys + i + 1, sizeof(int64_t) * (size_t)(m->size - i));
    memmove(m->vals + i, m->vals + i + 1, sizeof(int64_t) * (size_t)(m->size - i));
  }
  if (m->size * 4 < m->idxcap && m->idxcap > 16) {
    map_index_rebuild(m);
  } else if (m->idxcap > 0) {
    memset(m->idx, 0, sizeof(int32_t) * (size_t)m->idxcap);
    uint32_t mask = (uint32_t)m->idxcap - 1;
    for (int32_t j = 0; j < m->size; j++) {
      uint32_t h = map_hash(m->keys[j]) & mask;
      while (m->idx[h] != 0) h = (h + 1) & mask;
      m->idx[h] = j + 1;
    }
  }
  return old;
}

int32_t jc_map_size(int64_t mi) {
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) return jc_skipmap_size(mi);
  return ((jc_map *)(intptr_t)mi)->size;
}

void jc_map_clear(int64_t mi) {
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) { jc_skipmap_clear(mi); return; }
  jc_map *m = (jc_map *)(intptr_t)mi;
  m->size = 0;
  if (m->idxcap > 0) memset(m->idx, 0, sizeof(int32_t) * (size_t)m->idxcap);
}

/* ---------------------------------------------------------------- enums */

void jc_enum_init(int64_t e, int64_t name, int32_t ordinal) {
  jc_enum *en = (jc_enum *)(intptr_t)e;
  en->name = (jc_string *)(intptr_t)name;
  en->ordinal = ordinal;
}

int64_t jc_enum_name(int64_t e) {
  if (e == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_enum *)(intptr_t)e)->name;
}

int32_t jc_enum_ordinal(int64_t e) {
  if (e == 0) jc_throw_null();
  return ((jc_enum *)(intptr_t)e)->ordinal;
}

int32_t jc_enum_compareTo(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  return ((jc_enum *)(intptr_t)a)->ordinal - ((jc_enum *)(intptr_t)b)->ordinal;
}

/* ---------------------------------------------------------------- chars */

int32_t jc_false(void) { return 0; }
int32_t jc_true(void) { return 1; }

int32_t jc_char_isDigit(int32_t c) { return c >= 0 && c < 0x110000 && iswdigit((wint_t)c) ? 1 : 0; }
int32_t jc_char_isLetter(int32_t c) { return c >= 0 && c < 0x110000 && iswalpha((wint_t)c) ? 1 : 0; }
int32_t jc_char_isLetterOrDigit(int32_t c) { return c >= 0 && c < 0x110000 && iswalnum((wint_t)c) ? 1 : 0; }
int32_t jc_char_isWhitespace(int32_t c) { return c >= 0 && c < 0x110000 && iswspace((wint_t)c) ? 1 : 0; }
int32_t jc_char_isSpaceChar(int32_t c) { return (c == ' ' || c == 0xA0 || (c >= 0x2000 && c <= 0x200A) || c == 0x1680 || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000) ? 1 : 0; }
int32_t jc_char_isUpperCase(int32_t c) { return c >= 0 && c < 0x110000 && iswupper((wint_t)c) ? 1 : 0; }
int32_t jc_char_isLowerCase(int32_t c) { return c >= 0 && c < 0x110000 && iswlower((wint_t)c) ? 1 : 0; }
int32_t jc_char_isAlphabetic(int32_t c) { return c >= 0 && c < 0x110000 && iswalpha((wint_t)c) ? 1 : 0; }
int32_t jc_char_isJavaIdentifierStart(int32_t c) { return (c == '_' || c == '$' || (c >= 0 && c < 0x110000 && iswalpha((wint_t)c))) ? 1 : 0; }
int32_t jc_char_isJavaIdentifierPart(int32_t c) { return (c == '_' || c == '$' || (c >= 0 && c < 0x110000 && iswalnum((wint_t)c))) ? 1 : 0; }
int32_t jc_char_toUpperCase(int32_t c) { return c >= 0 && c < 0x110000 ? (int32_t)towupper((wint_t)c) : c; }
int32_t jc_char_toLowerCase(int32_t c) { return c >= 0 && c < 0x110000 ? (int32_t)towlower((wint_t)c) : c; }

static int64_t new_list_obj(void);

static int64_t str_slice16(const uint16_t *src, int32_t len) {
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = g_string;
  s->length = len;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len > 0) memcpy(s->chars, src, sizeof(uint16_t) * (size_t)len);
  s->chars[len] = 0;
  return (int64_t)(intptr_t)s;
}

static int64_t str_list_of_chars(int64_t s, int32_t codePoints) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int64_t list = new_list_obj();
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (codePoints && c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
      uint32_t d = str->chars[i + 1];
      if (d >= 0xDC00 && d <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
        i++;
      }
    }
    jc_list_add(list, jc_box(g_integer, (int64_t)c));
  }
  return jc_stream_new(list, 1);
}

int64_t jc_str_chars(int64_t s) { return str_list_of_chars(s, 0); }
int64_t jc_str_code_points(int64_t s) { return str_list_of_chars(s, 1); }

int32_t jc_str_isBlank(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (!(c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0B || c == 0x0C || c == 0xA0 ||
          (c >= 0x2000 && c <= 0x200A) || c == 0x1680 || c == 0x2028 || c == 0x2029 || c == 0x202F ||
          c == 0x205F || c == 0x3000)) {
      return 0;
    }
  }
  return 1;
}

static int32_t is_space_char(uint32_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0B || c == 0x0C || c == 0xA0 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x1680 || c == 0x2028 || c == 0x2029 || c == 0x202F ||
         c == 0x205F || c == 0x3000;
}

static int64_t str_slice(int64_t s, int32_t from, int32_t to) {
  jc_string *str = (jc_string *)(intptr_t)s;
  if (from < 0) from = 0;
  if (to > str->length) to = str->length;
  if (to < from) to = from;
  return str_slice16(str->chars + from, to - from);
}

int64_t jc_str_strip_leading(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t i = 0;
  while (i < str->length && is_space_char(str->chars[i])) i++;
  return str_slice(s, i, str->length);
}

int64_t jc_str_strip_trailing(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t j = str->length;
  while (j > 0 && is_space_char(str->chars[j - 1])) j--;
  return str_slice(s, 0, j);
}

int64_t jc_str_strip(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t i = 0, j = str->length;
  while (i < j && is_space_char(str->chars[i])) i++;
  while (j > i && is_space_char(str->chars[j - 1])) j--;
  return str_slice(s, i, j);
}

int64_t jc_str_repeat(int64_t s, int32_t n) {
  if (s == 0) jc_throw_null();
  if (n < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "count is negative");
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  int64_t sb = jc_sb_new();
  for (int32_t k = 0; k < n; k++) {
    for (int32_t i = 0; i < str->length; i++) jc_sb_append_char(sb, str->chars[i]);
  }
  return jc_sb_to_string(sb);
}

int64_t jc_str_lines(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int64_t list = new_list_obj();
  int32_t start = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c == '\n' || c == '\r') {
      jc_list_add(list, str_slice(s, start, i));
      if (c == '\r' && i + 1 < str->length && str->chars[i + 1] == '\n') i++;
      start = i + 1;
    }
  }
  if (start < str->length) jc_list_add(list, str_slice(s, start, str->length));
  return jc_stream_new(list, 0);
}

int32_t jc_str_codePointAt(int64_t s, int32_t i) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (i < 0 || i >= str->length) jc_throw_aioobe();
  uint32_t c = str->chars[i];
  if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
    uint32_t d = str->chars[i + 1];
    if (d >= 0xDC00 && d <= 0xDFFF) return (int32_t)(0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00));
  }
  return (int32_t)c;
}

/* ---------------------------------------------------------------- boxes */

int64_t jc_box(jc_class *k, int64_t v) {
  /* Cache small Integer/Long values like the JDK does; hot loops box a lot. */
  if ((k == g_integer || k == g_long) && v >= -128 && v <= 127) {
    static int64_t cache_int[256];
    static int64_t cache_long[256];
    static int ready;
    if (!ready) {
      memset(cache_int, 0, sizeof cache_int);
      memset(cache_long, 0, sizeof cache_long);
      ready = 1;
    }
    int64_t *cache = k == g_integer ? cache_int : cache_long;
    int idx = (int)(v + 128);
    if (!cache[idx]) {
      jc_object *o = (jc_object *)jc_alloc(k);
      memcpy((char *)o + 8, &v, 8);
      cache[idx] = (int64_t)(intptr_t)o;
    }
    return cache[idx];
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  memcpy((char *)o + 8, &v, 8);
  return (int64_t)(intptr_t)o;
}

void jc_box_init(int64_t o, int64_t v) {
  memcpy((char *)(intptr_t)o + 8, &v, 8);
}

int64_t jc_unbox(int64_t o) {
  if (o == 0) jc_throw_null();
  return boxed_value((jc_object *)(intptr_t)o);
}

int64_t jc_box_true(void) { return jc_box(g_boolean, 1); }
int64_t jc_box_false(void) { return jc_box(g_boolean, 0); }

int32_t jc_box_isnan(int64_t o) {
  if (o == 0) return 0;
  jc_object *obj = (jc_object *)(intptr_t)o;
  int64_t v = boxed_value(obj);
  if (obj->klass == g_doublebox) return isnan(d_of_bits(v)) ? 1 : 0;
  float f;
  uint32_t u = (uint32_t)v;
  memcpy(&f, &u, 4);
  return isnan(f) ? 1 : 0;
}

int32_t jc_box_isinfinite(int64_t o) {
  if (o == 0) return 0;
  jc_object *obj = (jc_object *)(intptr_t)o;
  int64_t v = boxed_value(obj);
  if (obj->klass == g_doublebox) return isinf(d_of_bits(v)) ? 1 : 0;
  float f;
  uint32_t u = (uint32_t)v;
  memcpy(&f, &u, 4);
  return isinf(f) ? 1 : 0;
}

int64_t jc_box_to_string(int64_t o) {
  if (o == 0) return jc_string_from_utf8("null", 4);
  return box_to_string((jc_object *)(intptr_t)o);
}

int32_t jc_box_hashCode(int64_t o) {
  if (o == 0) return 0;
  jc_object *obj = (jc_object *)(intptr_t)o;
  int64_t v = boxed_value(obj);
  if (obj->klass == g_integer) return (int32_t)v;
  if (obj->klass == g_long) return (int32_t)(v ^ ((uint64_t)v >> 32));
  if (obj->klass == g_boolean) return v != 0 ? 1231 : 1237;
  if (obj->klass == g_character) return (int32_t)v;
  if (obj->klass == g_short || obj->klass == g_byte) return (int32_t)(int16_t)v;
  if (obj->klass == g_doublebox) return (int32_t)(v ^ ((uint64_t)v >> 32));
  return (int32_t)v;
}

int32_t jc_box_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_object *x = (jc_object *)(intptr_t)a;
  jc_object *y = (jc_object *)(intptr_t)b;
  if (x->klass != y->klass) return 0;
  int64_t va = boxed_value(x), vb = boxed_value(y);
  if (x->klass == g_doublebox) {
    double da, db;
    memcpy(&da, &va, 8);
    memcpy(&db, &vb, 8);
    return da == db ? 1 : 0;
  }
  if (x->klass == g_floatbox) {
    float fa, fb;
    uint32_t ua = (uint32_t)va, ub = (uint32_t)vb;
    memcpy(&fa, &ua, 4);
    memcpy(&fb, &ub, 4);
    return fa == fb ? 1 : 0;
  }
  return va == vb ? 1 : 0;
}

/* ---------------------------------------------------------------- throws */

void jc_throw_class(jc_class *k, const char *msg) {
  if (getenv("JC_TRACE")) fprintf(stderr, "throw %s: %s\n", k ? k->name : "(null)", msg ? msg : "");
  if (!k) {
    fprintf(stderr, "jc: uncaught internal error: %s\n", msg ? msg : "");
    exit(1);
  }
  jc_throwable *t = (jc_throwable *)jc_alloc(k);
  if (msg) t->message = (jc_string *)(intptr_t)jc_string_from_utf8(msg, (int32_t)strlen(msg));
  jc_throw((int64_t)(intptr_t)t);
}

void jc_throw_null(void) { jc_throw_class(g_npe, "null"); }
void jc_throw_aioobe(void) { jc_throw_class(g_aioobe, "array index out of bounds"); }
void jc_throw_arith(void) { jc_throw_class(g_arith, "/ by zero"); }
void jc_throw_classcast(void) { jc_throw_class(g_cce, "class cast"); }
void jc_throw_negarr(void) { jc_throw_class(g_negarr, "negative array size"); }

static void print_class_name(FILE *f, jc_class *k) {
  const char *n = k ? k->name : "?";
  for (; *n; n++) fputc(*n == '/' ? '.' : *n, f);
}

void jc_print_uncaught(int64_t thread, int64_t obj) {
  fflush(stdout);
  int64_t nameObj = thread != 0 ? jc_thread_getName(thread) : 0;
  jc_string *name = nameObj != 0 ? (jc_string *)(intptr_t)nameObj : NULL;
  fputs("Exception in thread \"", stderr);
  if (name != NULL) {
    print_utf8(stderr, name->chars, name->length);
  } else {
    fputs("main", stderr);
  }
  fputs("\" ", stderr);
  if (obj == 0) {
    fputs("java.lang.NullPointerException\n", stderr);
    return;
  }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  print_class_name(stderr, t->klass);
  if (t->message) {
    fputs(": ", stderr);
    print_utf8(stderr, t->message->chars, t->message->length);
  }
  fputc('\n', stderr);
}

static void report_uncaught(int64_t obj) {
  fflush(stdout);
  int64_t cur = 0;
  if (jc_class_for_name("java/lang/Thread") != NULL) cur = jc_thread_current();
  jc_thread_dispatch_uncaught(cur, obj);
}

void jc_run_caught(void (*fn)(int64_t), int64_t arg) {
  jc_frame *f = jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    fn(arg);
    if (g_frames == f) jc_frame_pop();
  } else {
    int64_t ex = jc_take_pending();
    free(f);
    report_uncaught(ex);
  }
}

static void uncaught(int64_t obj) {
  report_uncaught(obj);
  jc_exit(1);
}

void jc_throw(int64_t obj) {
  g_pending = obj ? obj : (int64_t)(intptr_t)jc_alloc(g_npe);
  if (g_traces) snapshot_trace(g_pending);
  jc_frame *f = g_frames;
  /* Skip frames that only carry trace metadata (no handler installed). */
  while (f != NULL && !f->armed) {
    jc_frame *prev = f->prev;
    free(f);
    g_frames = prev;
    f = prev;
  }
  if (!f) uncaught(g_pending);
  g_throw_pc = f->pc;
  g_frames = f->prev;
  longjmp(f->env, 1);
}

int64_t jc_pending(void) { return g_pending; }

int64_t jc_take_pending(void) {
  int64_t v = g_pending;
  g_pending = 0;
  g_throw_pc = -1;
  return v;
}

int64_t jc_catch_call1(void *fn, int64_t a) {
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    ((void (*)(int64_t))fn)(a);
    jc_frame_pop();
    return 0;
  }
  return jc_take_pending();
}

int64_t jc_catch_call3(void *fn, int64_t a, int64_t b, int64_t c) {
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    ((void (*)(int64_t, int64_t, int64_t))fn)(a, b, c);
    jc_frame_pop();
    return 0;
  }
  return jc_take_pending();
}

void jc_rethrow(void) {
  jc_frame *f = g_frames;
  if (!f) uncaught(g_pending);
  g_throw_pc = f->pc;
  g_frames = f->prev;
  longjmp(f->env, 1);
}

/* ------------------------------------------------------ class initialization */

enum {
  JC_INIT_UNINITIALIZED = 0,
  JC_INIT_RUNNING = 1,
  JC_INIT_DONE = 2,
  JC_INIT_FAILED = 3
};

typedef struct jc_init_rec {
  jc_class *cls;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int32_t state;
  pthread_t owner;
  int64_t error;
  struct jc_init_rec *next;
} jc_init_rec;

static pthread_mutex_t g_init_table_mu = PTHREAD_MUTEX_INITIALIZER;
static jc_init_rec *g_init_recs;

static jc_init_rec *init_rec_for(jc_class *k) {
  pthread_mutex_lock(&g_init_table_mu);
  jc_init_rec *rec = g_init_recs;
  while (rec != NULL && rec->cls != k) rec = rec->next;
  if (rec == NULL) {
    rec = (jc_init_rec *)GC_MALLOC(sizeof(jc_init_rec));
    memset(rec, 0, sizeof *rec);
    rec->cls = k;
    pthread_mutex_init(&rec->mu, NULL);
    pthread_cond_init(&rec->cv, NULL);
    rec->state = JC_INIT_UNINITIALIZED;
    rec->next = g_init_recs;
    g_init_recs = rec;
  }
  pthread_mutex_unlock(&g_init_table_mu);
  return rec;
}

/* append_name copies a class name into buf, replacing '/' with '.'. */
static void append_dotted(char *buf, size_t cap, const char *name) {
  size_t i = 0;
  if (name == NULL) name = "?";
  for (; name[i] != '\0' && i + 1 < cap; i++) {
    buf[i] = name[i] == '/' ? '.' : name[i];
  }
  buf[i] = '\0';
}

static void throw_class_init_failed(jc_class *k, int64_t cause) {
  jc_class *ek = jc_class_for_name("java/lang/NoClassDefFoundError");
  if (ek == NULL) ek = jc_class_for_name("java/lang/Error");
  jc_throwable *t = (jc_throwable *)jc_alloc(ek);
  char buf[512] = "Could not initialize class ";
  size_t base = strlen(buf);
  append_dotted(buf + base, sizeof(buf) - base, k ? k->name : "?");
  t->message = (jc_string *)(intptr_t)jc_string_from_utf8(buf, (int32_t)strlen(buf));
  t->cause = (jc_throwable *)(intptr_t)cause;
  jc_throw((int64_t)(intptr_t)t);
}

static int64_t wrap_class_init_error(int64_t exc) {
  jc_class *err = jc_class_for_name("java/lang/Error");
  if (err != NULL && jc_instanceof(exc, err)) return exc;
  jc_class *eie = jc_class_for_name("java/lang/ExceptionInInitializerError");
  if (eie == NULL) return exc;
  jc_throwable *t = (jc_throwable *)jc_alloc(eie);
  t->message = NULL;
  t->cause = (jc_throwable *)(intptr_t)exc;
  return (int64_t)(intptr_t)t;
}

/* jc_ensure_class initializes a class or interface exactly once, following
 * the JLS procedure: recursive requests on the initializing thread return,
 * other threads wait, superclasses/default interfaces run before <clinit>,
 * failures mark the class erroneous, and non-Error throws are wrapped in
 * ExceptionInInitializerError. Locks are per class and released while the
 * initializer body runs, so superclass/interface initialization cannot form
 * implementation lock cycles. */
void jc_ensure_class(jc_class *k) {
  if (k == NULL || k->init == NULL) return;
  jc_init_rec *rec = init_rec_for(k);
  pthread_mutex_lock(&rec->mu);
  for (;;) {
    if (rec->state == JC_INIT_DONE) {
      pthread_mutex_unlock(&rec->mu);
      return;
    }
    if (rec->state == JC_INIT_FAILED) {
      int64_t cause = rec->error;
      pthread_mutex_unlock(&rec->mu);
      throw_class_init_failed(k, cause);
      return;
    }
    if (rec->state == JC_INIT_RUNNING) {
      if (pthread_equal(rec->owner, pthread_self())) {
        pthread_mutex_unlock(&rec->mu);
        return;
      }
      pthread_cond_wait(&rec->cv, &rec->mu);
      continue;
    }
    rec->state = JC_INIT_RUNNING;
    rec->owner = pthread_self();
    void (*body)(void) = k->init;
    pthread_mutex_unlock(&rec->mu);

    jc_frame *f = (jc_frame *)jc_frame_push();
    jc_frame_arm();
    int r = setjmp(f->env);
    if (r == 0) {
      body();
      jc_frame_pop();
      pthread_mutex_lock(&rec->mu);
      rec->state = JC_INIT_DONE;
      pthread_cond_broadcast(&rec->cv);
      pthread_mutex_unlock(&rec->mu);
      return;
    }
    /* jc_throw already removed the frame from the active stack. */
    free(f);
    int64_t exc = jc_take_pending();
    int64_t wrapped = wrap_class_init_error(exc);
    pthread_mutex_lock(&rec->mu);
    rec->state = JC_INIT_FAILED;
    rec->error = wrapped;
    pthread_cond_broadcast(&rec->cv);
    pthread_mutex_unlock(&rec->mu);
    jc_throw(wrapped);
    return;
  }
}

void jc_throwable_init(int64_t obj, int64_t msg) {
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = (jc_string *)(intptr_t)msg;
}

void jc_throwable_init_cause(int64_t obj, int64_t msg, int64_t cause) {
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = (jc_string *)(intptr_t)msg;
  t->cause = (jc_throwable *)(intptr_t)cause;
}

void jc_eie_init_cause(int64_t obj, int64_t cause) {
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = NULL;
  t->cause = (jc_throwable *)(intptr_t)cause;
}

void jc_throwable_init_obj(int64_t obj, int64_t detail) {
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  if (detail == 0) {
    t->message = NULL;
    return;
  }
  jc_object *o = (jc_object *)(intptr_t)detail;
  if (g_string && o->klass == g_string) {
    t->message = (jc_string *)o;
  } else {
    t->message = (jc_string *)(intptr_t)jc_obj_toString(detail);
  }
}

void jc_throwable_addSuppressed(int64_t obj, int64_t other) {
  (void)obj;
  (void)other;
}

int64_t jc_throwable_getSuppressed(int64_t obj) {
  (void)obj;
  jc_class *k = jc_class_for_name("[Ljava/lang/Throwable;");
  return (int64_t)(intptr_t)jc_newarray(k, 0, 8);
}

int64_t jc_throwable_getMessage(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_throwable *)(intptr_t)obj)->message;
}

int64_t jc_throwable_getCause(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_throwable *)(intptr_t)obj)->cause;
}

int64_t jc_throwable_initCause(int64_t obj, int64_t cause) {
  if (obj == 0) jc_throw_null();
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  if (t->cause != NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "cause already initialized");
    return 0;
  }
  t->cause = (jc_throwable *)(intptr_t)cause;
  return obj;
}

void jc_print_stack_trace(int64_t obj) {
  if (obj == 0) return;
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  print_class_name(stderr, t->klass);
  if (t->message) {
    fputs(": ", stderr);
    print_utf8(stderr, t->message->chars, t->message->length);
  }
  fputc('\n', stderr);
}

/* --------------------------------------------------- W4 collection helpers */

static jc_list *list_of(int64_t li) {
  if (li == 0) jc_throw_null();
  return (jc_list *)(intptr_t)li;
}

static jc_map *native_map_of(int64_t mi) {
  if (mi == 0) jc_throw_null();
  jc_class *k = jc_class_of(mi);
  if (k != NULL) {
    const char *n = k->name;
    if (strcmp(n, "java/util/HashMap") != 0 && strcmp(n, "java/util/LinkedHashMap") != 0 &&
        strcmp(n, "java/util/IdentityHashMap") != 0 && strcmp(n, "java/util/TreeMap") != 0 &&
        strcmp(n, "java/util/Properties") != 0 &&
        strcmp(n, "java/util/concurrent/ConcurrentHashMap") != 0 &&
        strcmp(n, "java/util/concurrent/ConcurrentSkipListMap") != 0) {
      jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "not a native map");
    }
  }
  return (jc_map *)(intptr_t)mi;
}

int32_t jc_list_isEmpty(int64_t li) {
  if (is_cow_list_obj(li)) return jc_cow_list_isEmpty(li);
  return list_of(li)->size == 0;
}

void jc_list_clear(int64_t li) {
  if (is_cow_list_obj(li)) { jc_cow_list_clear(li); return; }
  jc_list *l = list_of(li);
  l->size = 0;
}

static void list_bounds(jc_list *l, int32_t i) {
  if (i < 0 || i >= l->size) jc_throw_aioobe();
}

int64_t jc_list_set(int64_t li, int32_t i, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_set(li, i, v);
  jc_list *l = list_of(li);
  list_bounds(l, i);
  int64_t old = l->elems[i];
  l->elems[i] = v;
  return old;
}

int64_t jc_list_remove_at(int64_t li, int32_t i) {
  if (is_cow_list_obj(li)) return jc_cow_list_remove_at(li, i);
  jc_list *l = list_of(li);
  list_bounds(l, i);
  int64_t old = l->elems[i];
  if (i + 1 < l->size) memmove(l->elems + i, l->elems + i + 1, sizeof(int64_t) * (size_t)(l->size - i - 1));
  l->size--;
  return old;
}

int32_t jc_list_index_of(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_indexOf(li, v);
  jc_list *l = list_of(li);
  for (int32_t i = 0; i < l->size; i++) {
    if (key_equals(l->elems[i], v)) return i;
  }
  return -1;
}

int32_t jc_list_last_index_of(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_lastIndexOf(li, v);
  jc_list *l = list_of(li);
  for (int32_t i = l->size - 1; i >= 0; i--) {
    if (key_equals(l->elems[i], v)) return i;
  }
  return -1;
}

int32_t jc_list_contains(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_contains(li, v);
  return jc_list_index_of(li, v) >= 0;
}

int32_t jc_list_remove_obj(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_remove_obj(li, v);
  int32_t i = jc_list_index_of(li, v);
  if (i < 0) return 0;
  jc_list_remove_at(li, i);
  return 1;
}

void jc_list_add_at(int64_t li, int32_t i, int64_t v) {
  if (is_cow_list_obj(li)) { jc_cow_list_add_at(li, i, v); return; }
  jc_list *l = list_of(li);
  if (i < 0 || i > l->size) jc_throw_aioobe();
  list_grow(l, 1);
  if (i < l->size) memmove(l->elems + i + 1, l->elems + i, sizeof(int64_t) * (size_t)(l->size - i));
  l->elems[i] = v;
  l->size++;
}

int64_t jc_list_to_string(int64_t li) {
  if (is_cow_list_obj(li)) return jc_cow_list_to_string(li);
  jc_list *l = list_of(li);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < l->size; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, l->elems[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_map_get_or(int64_t mi, int64_t k, int64_t def) {
  if (is_skipmap_obj(mi)) return jc_skipmap_get_or(mi, k, def);
  int32_t i = map_find(native_map_of(mi), k);
  return i >= 0 ? ((jc_map *)(intptr_t)mi)->vals[i] : def;
}

static int64_t map_call_fn1(int64_t fn, int64_t a) {
  if (fn == 0) jc_throw_null();
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/Function"),
                           "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t))f)(fn, a);
}

static int64_t map_call_bifn(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/BiFunction"),
                           "apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t, int64_t))f)(fn, a, b);
}

static void map_call_biconsumer(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/BiConsumer"),
                           "accept", "(Ljava/lang/Object;Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t, int64_t))f)(fn, a, b);
}

int64_t jc_map_putIfAbsent(int64_t mi, int64_t k, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_putIfAbsent(mi, k, v);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i >= 0) return m->vals[i];
  return jc_map_put(mi, k, v);
}

int64_t jc_map_computeIfAbsent(int64_t mi, int64_t k, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_computeIfAbsent(mi, k, fn);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i >= 0) return m->vals[i];
  int64_t v = map_call_fn1(fn, k);
  if (v != 0) jc_map_put(mi, k, v);
  return v;
}

int64_t jc_map_computeIfPresent(int64_t mi, int64_t k, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_computeIfPresent(mi, k, fn);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i < 0) return 0;
  int64_t v = map_call_bifn(fn, k, m->vals[i]);
  if (v == 0) {
    jc_map_remove(mi, k);
  } else {
    jc_map_put(mi, k, v);
  }
  return v;
}

int64_t jc_map_compute(int64_t mi, int64_t k, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_compute(mi, k, fn);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  int64_t old = i >= 0 ? m->vals[i] : 0;
  int64_t v = map_call_bifn(fn, k, old);
  if (v == 0) {
    jc_map_remove(mi, k);
  } else {
    jc_map_put(mi, k, v);
  }
  return v;
}

int64_t jc_map_merge(int64_t mi, int64_t k, int64_t v, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_merge(mi, k, v, fn);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i < 0) {
    if (v != 0) jc_map_put(mi, k, v);
    return v;
  }
  int64_t nv = map_call_bifn(fn, m->vals[i], v);
  if (nv == 0) {
    jc_map_remove(mi, k);
  } else {
    jc_map_put(mi, k, nv);
  }
  return nv;
}

int64_t jc_map_replace(int64_t mi, int64_t k, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_replace(mi, k, v);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i < 0) return 0;
  int64_t old = m->vals[i];
  m->vals[i] = v;
  return old;
}

int32_t jc_map_replace_kvv(int64_t mi, int64_t k, int64_t expect, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_replace_kvv(mi, k, expect, v);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t i = map_find(m, k);
  if (i < 0 || !key_equals(m->vals[i], expect)) return 0;
  m->vals[i] = v;
  return 1;
}

void jc_map_forEach(int64_t mi, int64_t fn) {
  if (is_skipmap_obj(mi)) { jc_skipmap_forEach(mi, fn); return; }
  jc_map *m = (jc_map *)(intptr_t)mi;
  for (int32_t i = 0; i < m->size; i++) map_call_biconsumer(fn, m->keys[i], m->vals[i]);
}

void jc_map_replaceAll(int64_t mi, int64_t fn) {
  if (is_skipmap_obj(mi)) { jc_skipmap_replaceAll(mi, fn); return; }
  jc_map *m = (jc_map *)(intptr_t)mi;
  for (int32_t i = 0; i < m->size; i++) {
    m->vals[i] = map_call_bifn(fn, m->keys[i], m->vals[i]);
  }
}

int64_t jc_map_search_threshold(int64_t mi, int64_t threshold, int64_t fn) {
  (void)threshold;
  return jc_map_search(mi, fn);
}

int64_t jc_map_search(int64_t mi, int64_t fn) {
  jc_map *m = (jc_map *)(intptr_t)mi;
  for (int32_t i = 0; i < m->size; i++) {
    int64_t r = map_call_bifn(fn, m->keys[i], m->vals[i]);
    if (r != 0) return r;
  }
  return 0;
}

int32_t jc_map_contains_value(int64_t mi, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_contains_value(mi, v);
  jc_map *m = native_map_of(mi);
  for (int32_t i = 0; i < m->size; i++) {
    if (key_equals(m->vals[i], v)) return 1;
  }
  return 0;
}

int64_t jc_map_put_all(int64_t mi, int64_t other) {
  if (is_skipmap_obj(mi)) { jc_skipmap_putAll(mi, other); return 0; }
  jc_map *dst = native_map_of(mi);
  jc_map *src = native_map_of(other);
  for (int32_t i = 0; i < src->size; i++) jc_map_put(mi, src->keys[i], src->vals[i]);
  (void)dst;
  return 0;
}

int32_t jc_map_remove_kv(int64_t mi, int64_t k, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_remove_kv(mi, k, v);
  jc_map *m = native_map_of(mi);
  int32_t i = map_find(m, k);
  if (i < 0 || !key_equals(m->vals[i], v)) return 0;
  jc_map_remove(mi, k);
  return 1;
}

int64_t jc_map_values(int64_t mi) {
  if (is_skipmap_obj(mi)) return jc_skipmap_values(mi);
  jc_map *m = native_map_of(mi);
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  jc_list *l = (jc_list *)(intptr_t)o;
  for (int32_t i = 0; i < m->size; i++) jc_list_add((int64_t)(intptr_t)o, m->vals[i]);
  (void)l;
  return (int64_t)(intptr_t)o;
}

int64_t jc_map_to_string(int64_t mi) {
  if (is_skipmap_obj(mi)) return jc_skipmap_to_string(mi);
  jc_map *m = native_map_of(mi);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < m->size; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, m->keys[i]);
    jc_sb_append_char(sb, '=');
    jc_sb_append_obj(sb, m->vals[i]);
  }
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}

int32_t jc_map_isEmpty(int64_t mi) {
  if (is_skipmap_obj(mi)) return jc_skipmap_isEmpty(mi);
  return native_map_of(mi)->size == 0;
}

int32_t jc_set_isEmpty(int64_t s) { return jc_set_size(s) == 0; }

int64_t jc_set_to_string(int64_t s) {
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_to_string(s);
  if (is_skipset_obj(s)) return jc_skipset_to_string(s);
  if (is_treeset_obj(s)) return jc_treeset_to_string(s);
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set == NULL) return jc_string_from_utf8("[]", 2);
  jc_map *m = (jc_map *)(intptr_t)set->owner;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  int32_t written = 0;
  for (int32_t i = 0; i < m->size; i++) {
    if (written++ > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, m->keys[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

/* natural_compare orders strings and boxed primitives like Comparable. */
static int32_t natural_compare(int64_t a, int64_t b) {
  if (a == b) return 0;
  if (a == 0) return -1;
  if (b == 0) return 1;
  jc_class *ka = jc_class_of(a);
  jc_class *kb = jc_class_of(b);
  if (ka == g_string && kb == g_string) return jc_str_compareTo(a, b);
  if (ka != kb || !is_boxed(ka)) {
    jc_class *iface = jc_class_for_name("java/lang/Comparable");
    void *fn = jc_itab_lookup(ka, iface, "compareTo", "(Ljava/lang/Object;)I");
    return ((int32_t (*)(int64_t, int64_t))fn)(a, b);
  }
  const char *n = ka->name;
  if (strcmp(n, "java/lang/Boolean") == 0) {
    int32_t x = (int32_t)boxed_value((jc_object *)(intptr_t)a);
    int32_t y = (int32_t)boxed_value((jc_object *)(intptr_t)b);
    return x == y ? 0 : (x ? 1 : -1);
  }
  if (strcmp(n, "java/lang/Double") == 0) return jc_double_compare(jc_number_double(a), jc_number_double(b));
  if (strcmp(n, "java/lang/Float") == 0) return jc_float_compare(jc_number_float(a), jc_number_float(b));
  int64_t x = jc_number_long(a);
  int64_t y = jc_number_long(b);
  return x < y ? -1 : (x > y ? 1 : 0);
}

typedef struct list_cmp {
  int32_t natural;
  int64_t fn; /* comparator object */
  void *call;
} list_cmp;

static int32_t list_compare(list_cmp *c, int64_t a, int64_t b) {
  if (c->natural) return natural_compare(a, b);
  return ((int32_t (*)(int64_t, int64_t, int64_t))c->call)(c->fn, a, b);
}

/* list_merge_sort is a stable bottom-up merge sort over the element array. */
static void list_merge_sort(jc_list *l, list_cmp *c) {
  int32_t n = l->size;
  if (n < 2) return;
  int64_t *src = l->elems;
  int64_t *tmp = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t width = 1; width < n; width *= 2) {
    for (int32_t i = 0; i < n; i += 2 * width) {
      int32_t lo = i;
      int32_t mid = i + width < n ? i + width : n;
      int32_t hi = i + 2 * width < n ? i + 2 * width : n;
      int32_t left = lo, right = mid, k = lo;
      while (left < mid && right < hi) {
        if (list_compare(c, src[right], src[left]) < 0) {
          tmp[k++] = src[right++];
        } else {
          tmp[k++] = src[left++];
        }
      }
      while (left < mid) tmp[k++] = src[left++];
      while (right < hi) tmp[k++] = src[right++];
    }
    memcpy(src, tmp, sizeof(int64_t) * (size_t)n);
  }
}

static void list_sort_with(int64_t li, int32_t natural, int64_t cmp) {
  jc_list *l = list_of(li);
  list_cmp c;
  c.natural = natural;
  c.fn = cmp;
  c.call = NULL;
  if (!natural) {
    jc_class *iface = jc_class_for_name("java/util/Comparator");
    c.call = jc_itab_lookup(jc_class_of(cmp), iface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  }
  list_merge_sort(l, &c);
}

void jc_collections_sort(int64_t list) { list_sort_with(list, 1, 0); }
void jc_collections_sort_cmp(int64_t list, int64_t cmp) { list_sort_with(list, 0, cmp); }

void jc_collections_reverse(int64_t li) {
  jc_list *l = list_of(li);
  for (int32_t i = 0, j = l->size - 1; i < j; i++, j--) {
    int64_t t = l->elems[i];
    l->elems[i] = l->elems[j];
    l->elems[j] = t;
  }
}

void jc_collections_swap(int64_t li, int32_t i, int32_t j) {
  jc_list *l = list_of(li);
  list_bounds(l, i);
  list_bounds(l, j);
  int64_t t = l->elems[i];
  l->elems[i] = l->elems[j];
  l->elems[j] = t;
}

int32_t jc_collections_frequency(int64_t li, int64_t v) {
  jc_list *l = list_of(li);
  int32_t n = 0;
  for (int32_t i = 0; i < l->size; i++) {
    if (key_equals(l->elems[i], v)) n++;
  }
  return n;
}

static int64_t new_array_list(void) {
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_collections_empty_list(void) { return new_array_list(); }

int64_t jc_collections_singleton_list(int64_t v) {
  int64_t l = new_array_list();
  jc_list_add(l, v);
  return l;
}

int64_t jc_collections_empty_map(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_collections_empty_set(void) {
  return jc_map_keySet(jc_collections_empty_map());
}

int64_t jc_string_split_limit(int64_t s, int64_t regex, int32_t limit) {
  int64_t arr = jc_string_split(s, regex);
  if (limit <= 0 || arr == 0) return arr;
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length <= limit) return arr;
  jc_array *out = (jc_array *)jc_newarray(a->klass, limit, 8);
  int64_t *src = (int64_t *)a->data;
  int64_t *dst = (int64_t *)out->data;
  for (int32_t i = 0; i < limit; i++) dst[i] = src[i];
  return (int64_t)(intptr_t)out;
}

int64_t jc_collections_unmodifiable_list(int64_t l) { return l; }
int64_t jc_collections_unmodifiable_map(int64_t m) { return m; }
int64_t jc_collections_unmodifiable_set(int64_t s) { return s; }

/* ------------------------------------------------------------- W4 Optional */

int64_t jc_optional_empty(void) {
  return (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Optional"));
}

int64_t jc_optional_of(int64_t v) {
  if (v == 0) jc_throw_null();
  int64_t o = jc_optional_empty();
  *(int64_t *)((char *)(intptr_t)o + 8) = v;
  return o;
}

int64_t jc_optional_of_nullable(int64_t v) {
  if (v == 0) return jc_optional_empty();
  return jc_optional_of(v);
}

static int64_t optional_value(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int32_t jc_optional_isPresent(int64_t o) { return optional_value(o) != 0; }
int32_t jc_optional_isEmpty(int64_t o) { return optional_value(o) == 0; }

int64_t jc_optional_get(int64_t o) {
  int64_t v = optional_value(o);
  if (v == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No value present");
  }
  return v;
}

int64_t jc_optional_orElse(int64_t o, int64_t other) {
  int64_t v = optional_value(o);
  return v != 0 ? v : other;
}

int64_t jc_optional_orElseGet(int64_t o, int64_t supplier) {
  int64_t v = optional_value(o);
  if (v != 0) return v;
  jc_class *iface = jc_class_for_name("java/util/function/Supplier");
  void *fn = jc_itab_lookup(jc_class_of(supplier), iface, "get", "()Ljava/lang/Object;");
  return ((int64_t (*)(int64_t))fn)(supplier);
}

void jc_optional_ifPresent(int64_t o, int64_t consumer) {
  int64_t v = optional_value(o);
  if (v == 0) return;
  jc_class *iface = jc_class_for_name("java/util/function/Consumer");
  void *fn = jc_itab_lookup(jc_class_of(consumer), iface, "accept", "(Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t))fn)(consumer, v);
}

int64_t jc_optional_toString(int64_t o) {
  int64_t v = optional_value(o);
  if (v == 0) return jc_string_from_utf8("Optional.empty", 14);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("Optional[", 9));
  jc_sb_append_obj(sb, v);
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

/* --------------------------------------------------------- W4 String text */

int32_t jc_string_contains(int64_t s, int64_t sub) { return jc_str_indexOf_str(s, sub, 0) >= 0; }

int32_t jc_string_lastIndexOf_char(int64_t s, int32_t ch) {
  jc_string *str = as_str(s);
  for (int32_t i = str->length - 1; i >= 0; i--) {
    if (str->chars[i] == (uint16_t)ch) return i;
  }
  return -1;
}

int32_t jc_string_lastIndexOf_str(int64_t s, int64_t sub) {
  jc_string *str = as_str(s);
  jc_string *t = as_str(sub);
  if (t->length == 0) return str->length;
  for (int32_t i = str->length - t->length; i >= 0; i--) {
    int32_t j = 0;
    while (j < t->length && str->chars[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}

int64_t jc_string_repeat(int64_t s, int32_t n) {
  jc_string *str = as_str(s);
  if (n < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "count is negative");
  }
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < n; i++) jc_sb_append_str(sb, (int64_t)(intptr_t)str);
  return jc_sb_to_string(sb);
}

int64_t jc_string_join_array(int64_t sep, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t sb = jc_sb_new();
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (i > 0) jc_sb_append_str(sb, sep);
    jc_sb_append_obj(sb, elems[i]);
  }
  return jc_sb_to_string(sb);
}

int64_t jc_string_join_list(int64_t sep, int64_t list) {
  if (list == 0) jc_throw_null();
  jc_object *o = (jc_object *)(intptr_t)list;
  if (o->klass != g_list_class) {
    jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "join needs an ArrayList");
  }
  jc_list *l = (jc_list *)(intptr_t)list;
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < l->size; i++) {
    if (i > 0) jc_sb_append_str(sb, sep);
    jc_sb_append_obj(sb, l->elems[i]);
  }
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------------ W4 boxed compare */

int32_t jc_int_compare(int32_t a, int32_t b) { return a < b ? -1 : (a > b ? 1 : 0); }
int32_t jc_long_compare(int64_t a, int64_t b) { return a < b ? -1 : (a > b ? 1 : 0); }
int32_t jc_char_compare(int32_t a, int32_t b) { return a < b ? -1 : (a > b ? 1 : 0); }
int64_t jc_boolean_valueOf(int64_t s) {
  return jc_box(g_boolean, jc_boolean_parse(s));
}

int32_t jc_boolean_parse(int64_t s) {
  if (s == 0) return 0;
  jc_string *str = as_str(s);
  if (str->length != 4) return 0;
  uint16_t c0 = str->chars[0] | 0x20;
  return c0 == 't' && (str->chars[1] | 0x20) == 'r' && (str->chars[2] | 0x20) == 'u' &&
         (str->chars[3] | 0x20) == 'e';
}

/* ---------------------------------------------------- W4 sorted collections */

typedef struct jc_treemap {
  jc_class *klass;
  int32_t size;
  int32_t cap;
  int64_t *keys;
  int64_t *vals;
  int64_t cmp; /* Comparator object, 0 for natural ordering */
  int32_t desc; /* 1 when this is a descendingMap view */
} jc_treemap;

int64_t jc_tree_put(int64_t o, int64_t k, int64_t v);

static int32_t is_tree_map(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/TreeMap") == 0;
}

static jc_treemap *tree_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_treemap *)(intptr_t)o;
}

static int32_t tree_compare(jc_treemap *t, int64_t a, int64_t b) {
  int32_t c;
  if (t->cmp == 0) {
    c = natural_compare(a, b);
  } else {
    jc_class *iface = jc_class_for_name("java/util/Comparator");
    void *fn = jc_itab_lookup(jc_class_of(t->cmp), iface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
    c = ((int32_t (*)(int64_t, int64_t, int64_t))fn)(t->cmp, a, b);
  }
  return t->desc ? -c : c;
}

static void tree_reset(jc_treemap *t, int64_t cmp) {
  t->size = 0;
  t->cap = 0;
  t->keys = NULL;
  t->vals = NULL;
  t->cmp = cmp;
  t->desc = 0;
}

void jc_tree_init(int64_t o) { tree_reset(tree_of(o), 0); }

void jc_tree_init_cmp(int64_t o, int64_t cmp) {
  if (cmp == 0) jc_throw_null();
  tree_reset(tree_of(o), cmp);
}

static void tree_grow(jc_treemap *t, int32_t need) {
  if (t->size + need <= t->cap) return;
  int32_t cap = t->cap ? t->cap * 2 : 8;
  while (cap < t->size + need) cap *= 2;
  int64_t *keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  if (t->size) {
    memcpy(keys, t->keys, sizeof(int64_t) * (size_t)t->size);
    memcpy(vals, t->vals, sizeof(int64_t) * (size_t)t->size);
  }
  t->keys = keys;
  t->vals = vals;
  t->cap = cap;
}

/* tree_search returns the matching index, or -(insertion point) - 1. */
static int32_t tree_search(jc_treemap *t, int64_t k) {
  int32_t lo = 0, hi = t->size - 1;
  while (lo <= hi) {
    int32_t mid = lo + (hi - lo) / 2;
    int32_t c = tree_compare(t, k, t->keys[mid]);
    if (c == 0) return mid;
    if (c < 0) {
      hi = mid - 1;
    } else {
      lo = mid + 1;
    }
  }
  return -(lo + 1);
}

int64_t jc_tree_put(int64_t o, int64_t k, int64_t v) {
  jc_treemap *t = tree_of(o);
  int32_t at = tree_search(t, k);
  if (at >= 0) {
    int64_t old = t->vals[at];
    t->vals[at] = v;
    return old;
  }
  int32_t ins = -at - 1;
  tree_grow(t, 1);
  if (ins < t->size) {
    memmove(t->keys + ins + 1, t->keys + ins, sizeof(int64_t) * (size_t)(t->size - ins));
    memmove(t->vals + ins + 1, t->vals + ins, sizeof(int64_t) * (size_t)(t->size - ins));
  }
  t->keys[ins] = k;
  t->vals[ins] = v;
  t->size++;
  return 0;
}

static int64_t tree_range(int64_t o, int32_t hasFrom, int64_t from, int32_t fromInc,
                          int32_t hasTo, int64_t to, int32_t toInc) {
  jc_treemap *t = tree_of(o);
  jc_object *obj = (jc_object *)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_treemap *dst = (jc_treemap *)(intptr_t)obj;
  tree_reset(dst, t->cmp);
  for (int32_t i = 0; i < t->size; i++) {
    int64_t k = t->keys[i];
    if (hasFrom) {
      int32_t c = tree_compare(t, k, from);
      if (c < 0 || (c == 0 && !fromInc)) continue;
    }
    if (hasTo) {
      int32_t c = tree_compare(t, k, to);
      if (c > 0 || (c == 0 && !toInc)) continue;
    }
    jc_tree_put((int64_t)(intptr_t)obj, k, t->vals[i]);
  }
  return (int64_t)(intptr_t)obj;
}

int64_t jc_tree_sub_map(int64_t o, int64_t from, int32_t fromInc, int64_t to, int32_t toInc) {
  if (o == 0) jc_throw_null();
  return tree_range(o, 1, from, fromInc, 1, to, toInc);
}

int64_t jc_tree_sub_map_ii(int64_t o, int64_t from, int64_t to) {
  if (o == 0) jc_throw_null();
  return tree_range(o, 1, from, 1, 1, to, 0);
}

int64_t jc_tree_head_map_i(int64_t o, int64_t to) {
  if (o == 0) jc_throw_null();
  return tree_range(o, 0, 0, 0, 1, to, 0);
}

int64_t jc_tree_tail_map_i(int64_t o, int64_t from) {
  if (o == 0) jc_throw_null();
  return tree_range(o, 1, from, 1, 0, 0, 0);
}

int64_t jc_tree_head_map(int64_t o, int64_t to, int32_t toInc) {
  if (o == 0) jc_throw_null();
  return tree_range(o, 0, 0, 0, 1, to, toInc);
}

int64_t jc_tree_tail_map(int64_t o, int64_t from, int32_t fromInc) {
  if (o == 0) jc_throw_null();
  return tree_range(o, 1, from, fromInc, 0, 0, 0);
}

int64_t jc_tree_descending_map(int64_t o) {
  jc_treemap *t = tree_of(o);
  jc_object *obj = (jc_object *)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_treemap *dst = (jc_treemap *)(intptr_t)obj;
  tree_reset(dst, t->cmp);
  dst->desc = !t->desc;
  for (int32_t i = 0; i < t->size; i++) jc_tree_put((int64_t)(intptr_t)obj, t->keys[i], t->vals[i]);
  return (int64_t)(intptr_t)obj;
}

int64_t jc_tree_get(int64_t o, int64_t k) {
  jc_treemap *t = tree_of(o);
  int32_t at = tree_search(t, k);
  return at >= 0 ? t->vals[at] : 0;
}

int64_t jc_tree_get_or(int64_t o, int64_t k, int64_t def) {
  jc_treemap *t = tree_of(o);
  int32_t at = tree_search(t, k);
  return at >= 0 ? t->vals[at] : def;
}

void jc_tree_clear(int64_t o) {
  jc_treemap *t = tree_of(o);
  t->size = 0;
}

int32_t jc_tree_contains(int64_t o, int64_t k) { return tree_search(tree_of(o), k) >= 0; }

int64_t jc_tree_remove(int64_t o, int64_t k) {
  jc_treemap *t = tree_of(o);
  int32_t at = tree_search(t, k);
  if (at < 0) return 0;
  int64_t old = t->vals[at];
  if (at + 1 < t->size) {
    memmove(t->keys + at, t->keys + at + 1, sizeof(int64_t) * (size_t)(t->size - at - 1));
    memmove(t->vals + at, t->vals + at + 1, sizeof(int64_t) * (size_t)(t->size - at - 1));
  }
  t->size--;
  return old;
}

static void tree_require_entry(jc_treemap *t) {
  if (t->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "map is empty");
  }
}

int64_t jc_tree_firstKey(int64_t o) {
  jc_treemap *t = tree_of(o);
  tree_require_entry(t);
  return t->keys[0];
}

int64_t jc_tree_lastKey(int64_t o) {
  jc_treemap *t = tree_of(o);
  tree_require_entry(t);
  return t->keys[t->size - 1];
}

int64_t jc_tree_keySet(int64_t o) { return jc_map_keySet(o); }
int64_t jc_tree_entrySet(int64_t o) { return jc_map_entrySet(o); }
int64_t jc_tree_values(int64_t o) { return jc_map_values(o); }

/* java.util.TreeSet keeps a Set view over a TreeMap in slot 8. */
static int64_t treeset_view(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
  if (s == 0) jc_throw_null();
  return s;
}

static int64_t treeset_map(int64_t o) {
  int64_t s = treeset_view(o);
  jc_iter *it = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (it == NULL) jc_throw_null();
  return it->owner;
}

void jc_treeset_init(int64_t o) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_tree_init(m);
  *(int64_t *)((char *)(intptr_t)o + 8) = jc_map_keySet(m);
}

void jc_treeset_init_cmp(int64_t o, int64_t cmp) {
  if (cmp == 0) jc_throw_null();
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_tree_init_cmp(m, cmp);
  *(int64_t *)((char *)(intptr_t)o + 8) = jc_map_keySet(m);
}

int32_t jc_treeset_add(int64_t o, int64_t v) {
  int64_t m = treeset_map(o);
  int32_t had = jc_tree_contains(m, v);
  jc_tree_put(m, v, 1);
  return had ? 0 : 1;
}

int32_t jc_treeset_remove(int64_t o, int64_t v) {
  int64_t m = treeset_map(o);
  if (!jc_tree_contains(m, v)) return 0;
  jc_tree_remove(m, v);
  return 1;
}

int32_t jc_treeset_contains(int64_t o, int64_t v) { return jc_tree_contains(treeset_map(o), v); }
int32_t jc_treeset_size(int64_t o) { return jc_map_size(treeset_map(o)); }
int32_t jc_treeset_isEmpty(int64_t o) { return jc_map_isEmpty(treeset_map(o)); }
int64_t jc_treeset_iterator(int64_t o) { return jc_set_iterator(treeset_view(o)); }
int64_t jc_treeset_first(int64_t o) { return jc_tree_firstKey(treeset_map(o)); }
int64_t jc_treeset_last(int64_t o) { return jc_tree_lastKey(treeset_map(o)); }
int64_t jc_treeset_to_string(int64_t o) { return jc_set_to_string(treeset_view(o)); }

/* ------------------------------------------ W4 StringBuilder text editing */

static jc_sb *sb_of(int64_t v) {
  if (v == 0) jc_throw_null();
  return (jc_sb *)(intptr_t)v;
}

static void sb_check(jc_sb *b, int32_t at, int32_t max) {
  if (at < 0 || at > max) {
    char buf[96];
    snprintf(buf, sizeof buf, "index %d, length %d", at, b->len);
    jc_throw_class(jc_class_for_name("java/lang/StringIndexOutOfBoundsException"), buf);
  }
}

void jc_sb_insert_str(int64_t v, int32_t at, int64_t s) {
  jc_sb *b = sb_of(v);
  sb_check(b, at, b->len);
  jc_string *str = s == 0 ? NULL : (jc_string *)(intptr_t)s;
  int32_t n = str == NULL ? 4 : str->length;
  sb_reserve(b, n);
  memmove(b->data + at + n, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  if (str == NULL) {
    memcpy(b->data + at, u"null", sizeof(uint16_t) * 4);
  } else if (n > 0) {
    memcpy(b->data + at, str->chars, sizeof(uint16_t) * (size_t)n);
  }
  b->len += n;
  b->data[b->len] = 0;
}

void jc_sb_insert_char(int64_t v, int32_t at, int32_t c) {
  jc_sb *b = sb_of(v);
  sb_check(b, at, b->len);
  sb_reserve(b, 1);
  memmove(b->data + at + 1, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  b->data[at] = (uint16_t)c;
  b->len++;
  b->data[b->len] = 0;
}

void jc_sb_delete_range(int64_t v, int32_t start, int32_t end) {
  jc_sb *b = sb_of(v);
  if (end > b->len) end = b->len;
  sb_check(b, start, end);
  if (start == end) return;
  memmove(b->data + start, b->data + end, sizeof(uint16_t) * (size_t)(b->len - end));
  b->len -= end - start;
  b->data[b->len] = 0;
}

void jc_sb_delete_char_at(int64_t v, int32_t at) {
  jc_sb *b = sb_of(v);
  sb_check(b, at, b->len - 1);
  jc_sb_delete_range(v, at, at + 1);
}

void jc_sb_set_char_at(int64_t v, int32_t at, int32_t c) {
  jc_sb *b = sb_of(v);
  sb_check(b, at, b->len - 1);
  b->data[at] = (uint16_t)c;
}

int32_t jc_sb_char_at(int64_t v, int32_t at) {
  jc_sb *b = sb_of(v);
  sb_check(b, at, b->len - 1);
  return b->data[at];
}

static int32_t sb_find(jc_sb *b, jc_string *t, int32_t from) {
  if (t == NULL) return -1;
  if (from < 0) from = 0;
  for (int32_t i = from; i + t->length <= b->len; i++) {
    int32_t j = 0;
    while (j < t->length && b->data[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}

int32_t jc_sb_index_of_str(int64_t v, int64_t s) {
  jc_sb *b = sb_of(v);
  return sb_find(b, s == 0 ? NULL : (jc_string *)(intptr_t)s, 0);
}

int32_t jc_sb_index_of_str_from(int64_t v, int64_t s, int32_t from) {
  jc_sb *b = sb_of(v);
  return sb_find(b, s == 0 ? NULL : (jc_string *)(intptr_t)s, from);
}

int32_t jc_sb_last_index_of_str(int64_t v, int64_t s) {
  jc_sb *b = sb_of(v);
  if (s == 0) return -1;
  jc_string *t = (jc_string *)(intptr_t)s;
  for (int32_t i = b->len - t->length; i >= 0; i--) {
    int32_t j = 0;
    while (j < t->length && b->data[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}

int32_t jc_sb_capacity(int64_t v) { return sb_of(v)->cap; }

void jc_sb_ensure_capacity(int64_t v, int32_t min) {
  jc_sb *b = sb_of(v);
  if (min > b->cap) sb_reserve(b, min - b->len);
}

void jc_sb_insert_int(int64_t v, int32_t at, int32_t n) {
  jc_sb_insert_str(v, at, jc_int_to_string(n));
}

void jc_sb_insert_long(int64_t v, int32_t at, int64_t n) {
  jc_sb_insert_str(v, at, jc_long_to_string(n));
}

int32_t jc_sb_code_point_at(int64_t v, int32_t at) {
  jc_sb *b = sb_of(v);
  sb_check(b, at, b->len - 1);
  uint32_t c = b->data[at];
  if (c >= 0xD800 && c <= 0xDBFF && at + 1 < b->len) {
    uint32_t d = b->data[at + 1];
    if (d >= 0xDC00 && d <= 0xDFFF) return (int32_t)(0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00));
  }
  return (int32_t)c;
}

void jc_sb_append_seq(int64_t v, int64_t seq) {
  if (seq == 0) {
    jc_sb_append_str(v, jc_string_from_utf8("null", 4));
    return;
  }
  const char *name = jc_class_of(seq)->name;
  if (strcmp(name, "java/lang/StringBuilder") == 0 || strcmp(name, "java/lang/StringBuffer") == 0) {
    jc_sb *b = sb_of(v);
    jc_sb *src = sb_of(seq);
    sb_reserve(b, src->len);
    if (src->len > 0) memcpy(b->data + b->len, src->data, sizeof(uint16_t) * (size_t)src->len);
    b->len += src->len;
    b->data[b->len] = 0;
    return;
  }
  jc_sb_append_str(v, jc_obj_toString(seq));
}

void jc_sb_append_chars_range(int64_t v, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_sb *b = sb_of(v);
  sb_reserve(b, len);
  if (len > 0) memcpy(b->data + b->len, a->data + (size_t)off * 2, sizeof(uint16_t) * (size_t)len);
  b->len += len;
  b->data[b->len] = 0;
}

int64_t jc_sb_substring(int64_t v, int32_t start, int32_t end) {
  jc_sb *b = sb_of(v);
  if (end > b->len) end = b->len;
  sb_check(b, start, end);
  int64_t sb = jc_sb_new();
  jc_sb *out = (jc_sb *)(intptr_t)sb;
  sb_reserve(out, end - start);
  if (end > start) memcpy(out->data, b->data + start, sizeof(uint16_t) * (size_t)(end - start));
  out->len = end - start;
  out->data[out->len] = 0;
  return jc_sb_to_string(sb);
}

int64_t jc_sb_substring_from(int64_t v, int32_t start) {
  jc_sb *b = sb_of(v);
  return jc_sb_substring(v, start, b->len);
}

void jc_sb_insert_obj(int64_t v, int32_t at, int64_t obj) {
  jc_sb_insert_str(v, at, jc_obj_toString(obj));
}

void jc_sb_replace_range(int64_t v, int32_t start, int32_t end, int64_t s) {
  jc_sb_delete_range(v, start, end);
  jc_sb_insert_str(v, start, s);
}

void jc_sb_set_length(int64_t v, int32_t n) {
  jc_sb *b = sb_of(v);
  if (n < 0) {
    jc_throw_class(jc_class_for_name("java/lang/StringIndexOutOfBoundsException"), "negative length");
  }
  sb_reserve(b, n);
  if (n > b->len) memset(b->data + b->len, 0, sizeof(uint16_t) * (size_t)(n - b->len));
  b->len = n;
  b->data[b->len] = 0;
}

void jc_sb_append_chars(int64_t v, int64_t arr) {
  if (arr == 0) return;
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_sb *b = sb_of(v);
  sb_reserve(b, a->length);
  if (a->length > 0) memcpy(b->data + b->len, a->data, sizeof(uint16_t) * (size_t)a->length);
  b->len += a->length;
  b->data[b->len] = 0;
}

/* -------------------------------------------------------- W4 array helpers */

int64_t jc_arrays_as_list(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) jc_list_add((int64_t)(intptr_t)o, elems[i]);
  return (int64_t)(intptr_t)o;
}

int64_t jc_arrays_copy_of(int64_t arr, int32_t newLen) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_array *out = (jc_array *)jc_newarray(a->klass, newLen, a->elem_size);
  int32_t n = a->length < newLen ? a->length : newLen;
  if (n > 0) memcpy(out->data, a->data, (size_t)n * (size_t)a->elem_size);
  return (int64_t)(intptr_t)out;
}

int64_t jc_arrays_copy_of_range(int64_t arr, int32_t from, int32_t to) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from < 0 || from > to || from > a->length) jc_throw_aioobe();
  jc_array *out = (jc_array *)jc_newarray(a->klass, to - from, a->elem_size);
  int32_t n = (to < a->length ? to : a->length) - from;
  if (n > 0) memcpy(out->data, (char *)a->data + (size_t)from * (size_t)a->elem_size, (size_t)n * (size_t)a->elem_size);
  return (int64_t)(intptr_t)out;
}

static int64_t arrays_to_string_int64(const int64_t *src, int32_t n, const char *fmt) {
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  char buf[64];
  for (int32_t i = 0; i < n; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    snprintf(buf, sizeof buf, fmt, (long long)src[i]);
    jc_sb_append_str(sb, jc_string_from_utf8(buf, (int32_t)strlen(buf)));
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_arrays_to_string_obj(int64_t arr) {
  if (arr == 0) {
    jc_class *k = jc_class_for_name("java/lang/StringBuilder");
    (void)k;
    return jc_string_from_utf8("null", 4);
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, elems[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_arrays_to_string_int(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t tmp[a->length > 0 ? a->length : 1];
  int32_t *src = (int32_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) tmp[i] = src[i];
  return arrays_to_string_int64(tmp, a->length, "%lld");
}

int64_t jc_arrays_to_string_long(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  return arrays_to_string_int64((int64_t *)a->data, a->length, "%lld");
}

int64_t jc_arrays_to_string_char(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  uint16_t *src = (uint16_t *)a->data;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < a->length; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_char(sb, src[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_arrays_to_string_byte(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t tmp[a->length > 0 ? a->length : 1];
  int8_t *src = (int8_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) tmp[i] = src[i];
  return arrays_to_string_int64(tmp, a->length, "%lld");
}

int64_t jc_arrays_to_string_short(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t tmp[a->length > 0 ? a->length : 1];
  int16_t *src = (int16_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) tmp[i] = src[i];
  return arrays_to_string_int64(tmp, a->length, "%lld");
}

int64_t jc_arrays_to_string_boolean(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  uint8_t *src = (uint8_t *)a->data;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < a->length; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_str(sb, jc_string_from_utf8(src[i] ? "true" : "false", src[i] ? 4 : 5));
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_arrays_to_string_double(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  int64_t *src = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_double(sb, src[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_arrays_to_string_float(int64_t arr) {
  if (arr == 0) return jc_string_from_utf8("null", 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  int64_t *src = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_float(sb, src[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------- W4 Collections min/max */

static int32_t list_extreme_index(jc_list *l, int64_t cmp, int32_t wantMax) {
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "empty list");
  }
  int32_t best = 0;
  int32_t (*call)(int64_t, int64_t, int64_t) = NULL;
  if (cmp != 0) {
    jc_class *iface = jc_class_for_name("java/util/Comparator");
    call = (int32_t (*)(int64_t, int64_t, int64_t))jc_itab_lookup(jc_class_of(cmp), iface, "compare",
                                                                  "(Ljava/lang/Object;Ljava/lang/Object;)I");
  }
  for (int32_t i = 1; i < l->size; i++) {
    int32_t c = cmp != 0 ? call(cmp, l->elems[i], l->elems[best]) : natural_compare(l->elems[i], l->elems[best]);
    if (wantMax ? c > 0 : c < 0) best = i;
  }
  return best;
}

int64_t jc_collections_min(int64_t li) {
  jc_list *l = list_of(li);
  return l->elems[list_extreme_index(l, 0, 0)];
}

int64_t jc_collections_max(int64_t li) {
  jc_list *l = list_of(li);
  return l->elems[list_extreme_index(l, 0, 1)];
}

int64_t jc_collections_min_cmp(int64_t li, int64_t cmp) {
  jc_list *l = list_of(li);
  return l->elems[list_extreme_index(l, cmp, 0)];
}

int64_t jc_collections_max_cmp(int64_t li, int64_t cmp) {
  jc_list *l = list_of(li);
  return l->elems[list_extreme_index(l, cmp, 1)];
}

/* -------------------------------------------------------- W4 Math extras */

int32_t jc_math_floorMod_i(int32_t a, int32_t b) {
  int32_t r = a % b;
  if ((r != 0) && ((r ^ b) < 0)) r += b;
  return r;
}

int64_t jc_math_floorMod_l(int64_t a, int64_t b) {
  int64_t r = a % b;
  if ((r != 0) && ((r ^ b) < 0)) r += b;
  return r;
}

int32_t jc_math_floorDiv_i(int32_t a, int32_t b) {
  int32_t q = a / b;
  if ((a % b != 0) && ((a ^ b) < 0)) q--;
  return q;
}

int32_t jc_math_addExact_i(int32_t a, int32_t b) {
  int32_t r;
  if (__builtin_add_overflow(a, b, &r)) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "integer overflow");
  }
  return r;
}

int32_t jc_math_multiplyExact_i(int32_t a, int32_t b) {
  int32_t r;
  if (__builtin_mul_overflow(a, b, &r)) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "integer overflow");
  }
  return r;
}

int32_t jc_math_toIntExact(int64_t v) {
  if (v < -2147483648LL || v > 2147483647LL) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "integer overflow");
  }
  return (int32_t)v;
}

int32_t jc_math_sum_i(int32_t a, int32_t b) { return a + b; }
int64_t jc_math_sum_l(int64_t a, int64_t b) { return a + b; }

/* ------------------------------------------- W4 LinkedList / ArrayDeque */

int64_t jc_list_remove_first(int64_t li) {
  jc_list *l = list_of(li);
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  return jc_list_remove_at(li, 0);
}

int64_t jc_list_remove_last(int64_t li) {
  jc_list *l = list_of(li);
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  return jc_list_remove_at(li, l->size - 1);
}

int64_t jc_list_peek_first(int64_t li) {
  jc_list *l = list_of(li);
  return l->size == 0 ? 0 : l->elems[0];
}

int64_t jc_list_peek_last(int64_t li) {
  jc_list *l = list_of(li);
  return l->size == 0 ? 0 : l->elems[l->size - 1];
}

int64_t jc_list_get_first(int64_t li) {
  jc_list *l = list_of(li);
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  return l->elems[0];
}

int64_t jc_list_get_last(int64_t li) {
  jc_list *l = list_of(li);
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  return l->elems[l->size - 1];
}

void jc_list_push(int64_t li, int64_t v) { jc_list_add_at(li, 0, v); }

int64_t jc_list_poll(int64_t li) {
  jc_list *l = list_of(li);
  return l->size == 0 ? 0 : jc_list_remove_at(li, 0);
}

int64_t jc_list_pop(int64_t li) { return jc_list_remove_first(li); }

int64_t jc_list_poll_last(int64_t li) {
  jc_list *l = list_of(li);
  return l->size == 0 ? 0 : jc_list_remove_at(li, l->size - 1);
}

/* --------------------------------------------------- W4 PriorityQueue */

typedef struct jc_pq {
  jc_class *klass;
  int32_t size;
  int32_t cap;
  int64_t *elems;
  int64_t cmp; /* Comparator, 0 for natural ordering */
} jc_pq;

static jc_pq *pq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_pq *)(intptr_t)o;
}

int32_t jc_natural_compare(int64_t a, int64_t b) { return natural_compare(a, b); }

static int32_t pq_compare(jc_pq *q, int64_t a, int64_t b) {
  if (q->cmp == 0) return natural_compare(a, b);
  jc_class *iface = jc_class_for_name("java/util/Comparator");
  void *fn = jc_itab_lookup(jc_class_of(q->cmp), iface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(q->cmp, a, b);
}

static void pq_grow(jc_pq *q) {
  if (q->size < q->cap) return;
  int32_t cap = q->cap ? q->cap * 2 : 8;
  int64_t *elems = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  if (q->size) memcpy(elems, q->elems, sizeof(int64_t) * (size_t)q->size);
  q->elems = elems;
  q->cap = cap;
}

void jc_pq_init(int64_t o) {
  jc_pq *q = pq_of(o);
  q->size = 0;
  q->cap = 0;
  q->elems = NULL;
  q->cmp = 0;
}

void jc_pq_init_cmp(int64_t o, int64_t cmp) {
  if (cmp == 0) jc_throw_null();
  jc_pq_init(o);
  pq_of(o)->cmp = cmp;
}

int32_t jc_pq_add(int64_t o, int64_t v) {
  jc_pq *q = pq_of(o);
  pq_grow(q);
  int32_t i = q->size++;
  q->elems[i] = v;
  while (i > 0) {
    int32_t parent = (i - 1) / 2;
    if (pq_compare(q, q->elems[i], q->elems[parent]) >= 0) break;
    int64_t t = q->elems[i];
    q->elems[i] = q->elems[parent];
    q->elems[parent] = t;
    i = parent;
  }
  return 1;
}

int64_t jc_pq_peek(int64_t o) {
  jc_pq *q = pq_of(o);
  return q->size == 0 ? 0 : q->elems[0];
}

static void pq_sift_down(jc_pq *q, int32_t i) {
  for (;;) {
    int32_t l = i * 2 + 1, r = l + 1, best = i;
    if (l < q->size && pq_compare(q, q->elems[l], q->elems[best]) < 0) best = l;
    if (r < q->size && pq_compare(q, q->elems[r], q->elems[best]) < 0) best = r;
    if (best == i) return;
    int64_t t = q->elems[i];
    q->elems[i] = q->elems[best];
    q->elems[best] = t;
    i = best;
  }
}

int64_t jc_pq_poll(int64_t o) {
  jc_pq *q = pq_of(o);
  if (q->size == 0) return 0;
  int64_t out = q->elems[0];
  q->size--;
  if (q->size > 0) {
    q->elems[0] = q->elems[q->size];
    pq_sift_down(q, 0);
  }
  return out;
}

int64_t jc_pq_remove_at(int64_t o, int32_t i) {
  jc_pq *q = pq_of(o);
  if (i < 0 || i >= q->size) jc_throw_aioobe();
  int64_t out = q->elems[i];
  q->size--;
  if (i < q->size) {
    q->elems[i] = q->elems[q->size];
    pq_sift_down(q, i);
    /* the replacement may be smaller than its parent */
    int32_t k = i;
    while (k > 0) {
      int32_t parent = (k - 1) / 2;
      if (pq_compare(q, q->elems[k], q->elems[parent]) >= 0) break;
      int64_t t = q->elems[k];
      q->elems[k] = q->elems[parent];
      q->elems[parent] = t;
      k = parent;
    }
  }
  return out;
}

int32_t jc_pq_remove_obj(int64_t o, int64_t v) {
  jc_pq *q = pq_of(o);
  for (int32_t i = 0; i < q->size; i++) {
    if (key_equals(q->elems[i], v)) {
      jc_pq_remove_at(o, i);
      return 1;
    }
  }
  return 0;
}

int32_t jc_pq_contains(int64_t o, int64_t v) {
  jc_pq *q = pq_of(o);
  for (int32_t i = 0; i < q->size; i++) {
    if (key_equals(q->elems[i], v)) return 1;
  }
  return 0;
}

int32_t jc_pq_size(int64_t o) { return pq_of(o)->size; }
int32_t jc_pq_isEmpty(int64_t o) { return pq_of(o)->size == 0; }

void jc_pq_clear(int64_t o) { pq_of(o)->size = 0; }

int64_t jc_pq_iterator(int64_t o) { return iter_new("java/util/Iterator", 0, o); }

int64_t jc_pq_to_array(int64_t o, int64_t arr) { return jc_list_to_array(o, arr); }

int64_t jc_pq_to_string(int64_t o) {
  jc_pq *q = pq_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < q->size; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, q->elems[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------------ W4 java.util.stream */

typedef struct jc_stream {
  int32_t is_int;  /* 1 for IntStream */
  int32_t parallel; /* set by parallelStream()/parallel() */
  int64_t list;    /* backing ArrayList, elements boxed */
} jc_stream;

typedef struct jc_collector {
  int32_t kind; /* 0 toList, 1 toSet, 2 joining, 3 counting */
  int64_t sep;
  int64_t prefix;
  int64_t suffix;
} jc_collector;

static jc_stream *stream_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static jc_list *stream_list(int64_t o) { return (jc_list *)(intptr_t)stream_of(o)->list; }

static int64_t new_list_obj(void) {
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static void *stream_iface(int64_t obj, const char *iface, const char *name, const char *desc) {
  return jc_itab_lookup(jc_class_of(obj), jc_class_for_name(iface), name, desc);
}

int64_t jc_stream_new(int64_t list, int32_t is_int) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(is_int ? "java/util/stream/IntStream"
                                                                : "java/util/stream/Stream"));
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->is_int = is_int;
  s->list = list;
  *(jc_stream **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

/* coll_to_list materialises the elements of the supported sources. */
static int64_t coll_to_list(int64_t coll) {
  if (coll == 0) jc_throw_null();
  jc_class *k = jc_class_of(coll);
  const char *n = k->name;
  int64_t out = new_list_obj();
  if (strcmp(n, "java/util/ArrayList") == 0 || strcmp(n, "java/util/LinkedList") == 0 ||
      strcmp(n, "java/util/ArrayDeque") == 0) {
    jc_list *src = (jc_list *)(intptr_t)coll;
    for (int32_t i = 0; i < src->size; i++) jc_list_add(out, src->elems[i]);
    return out;
  }
  if (strcmp(n, "java/util/PriorityQueue") == 0) {
    jc_pq *q = (jc_pq *)(intptr_t)coll;
    for (int32_t i = 0; i < q->size; i++) jc_list_add(out, q->elems[i]);
    return out;
  }
  if (strcmp(n, "java/util/TreeSet") == 0) {
    jc_map *m = (jc_map *)(intptr_t)treeset_map(coll);
    for (int32_t i = 0; i < m->size; i++) jc_list_add(out, m->keys[i]);
    return out;
  }
  if (strcmp(n, "java/util/Set") == 0) {
    jc_iter *it = *(jc_iter **)((char *)(intptr_t)coll + 8);
    if (it == NULL) jc_throw_null();
    jc_map *m = (jc_map *)(intptr_t)it->owner;
    for (int32_t i = 0; i < m->size; i++) {
      jc_list_add(out, it->kind == 2 ? make_entry(it->owner, i) : m->keys[i]);
    }
    return out;
  }
  if (strcmp(n, "java/util/HashSet") == 0 || strcmp(n, "java/util/LinkedHashSet") == 0) {
    jc_iter *it = *(jc_iter **)((char *)(intptr_t)coll + 8);
    if (it == NULL) jc_throw_null();
    jc_map *m = (jc_map *)(intptr_t)it->owner;
    for (int32_t i = 0; i < m->size; i++) jc_list_add(out, m->keys[i]);
    return out;
  }
  if (strcmp(n, "java/util/concurrent/CopyOnWriteArrayList") == 0) {
    return jc_cow_list_snapshot(coll);
  }
  if (strcmp(n, "java/util/concurrent/CopyOnWriteArraySet") == 0 ||
      strcmp(n, "java/util/concurrent/ConcurrentSkipListSet") == 0 ||
      strcmp(n, "java/util/concurrent/LinkedTransferQueue") == 0 ||
      strcmp(n, "java/util/concurrent/DelayQueue") == 0) {
    int64_t it;
    if (strcmp(n, "java/util/concurrent/CopyOnWriteArraySet") == 0) it = jc_cow_set_iterator(coll);
    else if (strcmp(n, "java/util/concurrent/ConcurrentSkipListSet") == 0) it = jc_skipset_iterator(coll);
    else if (strcmp(n, "java/util/concurrent/LinkedTransferQueue") == 0) it = jc_ltq_iterator(coll);
    else it = jc_delay_iterator(coll);
    while (jc_iter_hasNext(it)) jc_list_add(out, jc_iter_next(it));
    return out;
  }
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "stream source");
  return out;
}

int64_t jc_stream_source(int64_t coll) { return jc_stream_new(coll_to_list(coll), 0); }

int64_t jc_stream_source_parallel(int64_t coll) {
  int64_t o = jc_stream_new(coll_to_list(coll), 0);
  stream_of(o)->parallel = 1;
  return o;
}

int64_t jc_stream_parallel(int64_t o) {
  stream_of(o)->parallel = 1;
  return o;
}

int64_t jc_stream_sequential(int64_t o) {
  stream_of(o)->parallel = 0;
  return o;
}

int32_t jc_stream_isParallel(int64_t o) { return stream_of(o)->parallel; }

int64_t jc_stream_of_array(int64_t arr) {
  int64_t list = new_list_obj();
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) jc_list_add(list, elems[i]);
  return jc_stream_new(list, 0);
}

int64_t jc_stream_reduce(int64_t o, int64_t identity, int64_t fn) {
  jc_list *l = stream_list(o);
  if (fn == 0) jc_throw_null();
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/BinaryOperator"),
                           "apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  int64_t acc = identity;
  for (int32_t i = 0; i < l->size; i++) {
    acc = ((int64_t (*)(int64_t, int64_t, int64_t))f)(fn, acc, l->elems[i]);
  }
  return acc;
}

int64_t jc_stream_reduce_opt(int64_t o, int64_t fn) {
  jc_list *l = stream_list(o);
  if (l->size == 0) return jc_optional_of_nullable(0);
  return jc_optional_of(jc_stream_reduce(o, l->elems[0], fn));
}

int64_t jc_stream_map(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  int64_t out = new_list_obj();
  void *call = stream_iface(fn, "java/util/function/Function", "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    jc_list_add(out, ((int64_t (*)(int64_t, int64_t))call)(fn, l->elems[i]));
  }
  return jc_stream_new(out, s->is_int);
}

int64_t jc_stream_filter(int64_t o, int64_t pred) {
  jc_stream *s = stream_of(o);
  int64_t out = new_list_obj();
  const char *iface = s->is_int ? "java/util/function/IntPredicate" : "java/util/function/Predicate";
  const char *desc = s->is_int ? "(I)Z" : "(Ljava/lang/Object;)Z";
  void *call = stream_iface(pred, iface, "test", desc);
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    if (s->is_int) {
      if (((int32_t (*)(int64_t, int32_t))call)(pred, (int32_t)jc_unbox(l->elems[i]))) {
        jc_list_add(out, l->elems[i]);
      }
    } else if (((int32_t (*)(int64_t, int64_t))call)(pred, l->elems[i])) {
      jc_list_add(out, l->elems[i]);
    }
  }
  return jc_stream_new(out, s->is_int);
}

void jc_stream_forEach(int64_t o, int64_t cons) {
  jc_stream *s = stream_of(o);
  const char *iface = s->is_int ? "java/util/function/IntConsumer" : "java/util/function/Consumer";
  const char *desc = s->is_int ? "(I)V" : "(Ljava/lang/Object;)V";
  void *call = stream_iface(cons, iface, "accept", desc);
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    if (s->is_int) {
      ((void (*)(int64_t, int32_t))call)(cons, (int32_t)jc_unbox(l->elems[i]));
    } else {
      ((void (*)(int64_t, int64_t))call)(cons, l->elems[i]);
    }
  }
}

int32_t jc_stream_count(int64_t o) { return stream_list(o)->size; }

int64_t jc_stream_sorted(int64_t o) {
  int64_t out = new_list_obj();
  jc_list *src = stream_list(o);
  for (int32_t i = 0; i < src->size; i++) jc_list_add(out, src->elems[i]);
  list_sort_with(out, 1, 0);
  return jc_stream_new(out, stream_of(o)->is_int);
}

int64_t jc_stream_sorted_cmp(int64_t o, int64_t cmp) {
  int64_t out = new_list_obj();
  jc_list *src = stream_list(o);
  for (int32_t i = 0; i < src->size; i++) jc_list_add(out, src->elems[i]);
  list_sort_with(out, 0, cmp);
  return jc_stream_new(out, stream_of(o)->is_int);
}

int64_t jc_stream_distinct(int64_t o) {
  jc_list *src = stream_list(o);
  int64_t out = new_list_obj();
  for (int32_t i = 0; i < src->size; i++) {
    if (jc_list_index_of(out, src->elems[i]) < 0) jc_list_add(out, src->elems[i]);
  }
  return jc_stream_new(out, stream_of(o)->is_int);
}

int64_t jc_stream_limit(int64_t o, int32_t n) {
  jc_list *src = stream_list(o);
  int64_t out = new_list_obj();
  int32_t lim = n < src->size ? n : src->size;
  for (int32_t i = 0; i < lim; i++) jc_list_add(out, src->elems[i]);
  return jc_stream_new(out, stream_of(o)->is_int);
}

int64_t jc_stream_skip(int64_t o, int32_t n) {
  jc_list *src = stream_list(o);
  int64_t out = new_list_obj();
  int32_t from = n < 0 ? 0 : n;
  for (int32_t i = from; i < src->size; i++) jc_list_add(out, src->elems[i]);
  return jc_stream_new(out, stream_of(o)->is_int);
}

static int64_t collector_of(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t c = *(int64_t *)((char *)(intptr_t)o + 8);
  if (c == 0) jc_throw_null();
  return c;
}

int64_t jc_collector_new(int32_t kind, int64_t sep, int64_t prefix, int64_t suffix) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/stream/Collector"));
  jc_collector *c = (jc_collector *)GC_MALLOC(sizeof(jc_collector));
  c->kind = kind;
  c->sep = sep;
  c->prefix = prefix;
  c->suffix = suffix;
  *(jc_collector **)((char *)o + 8) = c;
  return (int64_t)(intptr_t)o;
}

int64_t jc_collector_toList(void) { return jc_collector_new(0, 0, 0, 0); }
int64_t jc_collector_toSet(void) { return jc_collector_new(1, 0, 0, 0); }
int64_t jc_collector_joining(void) {
  return jc_collector_new(2, jc_string_from_utf8("", 0), jc_string_from_utf8("", 0), jc_string_from_utf8("", 0));
}
int64_t jc_collector_joining_sep(int64_t sep) {
  return jc_collector_new(2, sep, jc_string_from_utf8("", 0), jc_string_from_utf8("", 0));
}
int64_t jc_collector_joining3(int64_t sep, int64_t prefix, int64_t suffix) {
  return jc_collector_new(2, sep, prefix, suffix);
}
int64_t jc_collector_counting(void) { return jc_collector_new(3, 0, 0, 0); }

int64_t jc_stream_collect(int64_t o, int64_t coll) {
  jc_stream *s = stream_of(o);
  jc_collector *c = (jc_collector *)(intptr_t)collector_of(coll);
  jc_list *l = (jc_list *)(intptr_t)s->list;
  switch (c->kind) {
    case 0: {
      int64_t out = new_list_obj();
      for (int32_t i = 0; i < l->size; i++) jc_list_add(out, l->elems[i]);
      return out;
    }
    case 1: {
      int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
      jc_map_init(m);
      for (int32_t i = 0; i < l->size; i++) jc_map_put(m, l->elems[i], 1);
      return jc_map_keySet(m);
    }
    case 2: {
      int64_t sb = jc_sb_new();
      jc_sb_append_str(sb, c->prefix);
      for (int32_t i = 0; i < l->size; i++) {
        if (i > 0) jc_sb_append_str(sb, c->sep);
        jc_sb_append_obj(sb, l->elems[i]);
      }
      jc_sb_append_str(sb, c->suffix);
      return jc_sb_to_string(sb);
    }
    default:
      return jc_box(g_long, (int64_t)l->size);
  }
}

int32_t jc_stream_anyMatch(int64_t o, int64_t pred) {
  jc_stream *s = stream_of(o);
  const char *iface = s->is_int ? "java/util/function/IntPredicate" : "java/util/function/Predicate";
  const char *desc = s->is_int ? "(I)Z" : "(Ljava/lang/Object;)Z";
  void *call = stream_iface(pred, iface, "test", desc);
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    int32_t ok = s->is_int ? ((int32_t (*)(int64_t, int32_t))call)(pred, (int32_t)jc_unbox(l->elems[i]))
                           : ((int32_t (*)(int64_t, int64_t))call)(pred, l->elems[i]);
    if (ok) return 1;
  }
  return 0;
}

int32_t jc_stream_allMatch(int64_t o, int64_t pred) {
  jc_stream *s = stream_of(o);
  const char *iface = s->is_int ? "java/util/function/IntPredicate" : "java/util/function/Predicate";
  const char *desc = s->is_int ? "(I)Z" : "(Ljava/lang/Object;)Z";
  void *call = stream_iface(pred, iface, "test", desc);
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    int32_t ok = s->is_int ? ((int32_t (*)(int64_t, int32_t))call)(pred, (int32_t)jc_unbox(l->elems[i]))
                           : ((int32_t (*)(int64_t, int64_t))call)(pred, l->elems[i]);
    if (!ok) return 0;
  }
  return 1;
}

int32_t jc_stream_noneMatch(int64_t o, int64_t pred) { return jc_stream_anyMatch(o, pred) == 0; }

int64_t jc_stream_findFirst(int64_t o) {
  jc_list *l = stream_list(o);
  return l->size == 0 ? jc_optional_empty() : jc_optional_of(l->elems[0]);
}

int64_t jc_stream_toArray(int64_t o) {
  jc_list *l = stream_list(o);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/Object;"), l->size, 8);
  if (l->size) memcpy(a->data, l->elems, sizeof(int64_t) * (size_t)l->size);
  return (int64_t)(intptr_t)a;
}

int64_t jc_stream_toArray_fill(int64_t o, int64_t arr) {
  if (arr == 0) return jc_stream_toArray(o);
  return jc_list_to_array(stream_of(o)->list, arr);
}

int64_t jc_stream_mapToInt(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  int64_t out = new_list_obj();
  void *call = stream_iface(fn, "java/util/function/ToIntFunction", "applyAsInt", "(Ljava/lang/Object;)I");
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    int32_t v = ((int32_t (*)(int64_t, int64_t))call)(fn, l->elems[i]);
    jc_list_add(out, jc_box(g_integer, v));
  }
  return jc_stream_new(out, 1);
}

int64_t jc_intstream_range(int32_t from, int32_t to, int32_t closed) {
  int64_t list = new_list_obj();
  for (int64_t v = from; closed ? v <= (int64_t)to : v < (int64_t)to; v++) {
    jc_list_add(list, jc_box(g_integer, (int32_t)v));
  }
  return jc_stream_new(list, 1);
}

int64_t jc_intstream_map(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  int64_t out = new_list_obj();
  void *call = stream_iface(fn, "java/util/function/IntUnaryOperator", "applyAsInt", "(I)I");
  jc_list *l = (jc_list *)(intptr_t)s->list;
  for (int32_t i = 0; i < l->size; i++) {
    int32_t v = ((int32_t (*)(int64_t, int32_t))call)(fn, (int32_t)jc_unbox(l->elems[i]));
    jc_list_add(out, jc_box(g_integer, v));
  }
  return jc_stream_new(out, 1);
}

static int64_t optional_int_new(int32_t v, int32_t present) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/OptionalInt"));
  *(int32_t *)((char *)o + 8) = v;
  *(int32_t *)((char *)o + 16) = present;
  return (int64_t)(intptr_t)o;
}

int32_t jc_optint_isPresent(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + 16) != 0;
}

int32_t jc_optint_get(int64_t o) {
  if (!jc_optint_isPresent(o)) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No value present");
  }
  return *(int32_t *)((char *)(intptr_t)o + 8);
}

int32_t jc_optint_orElse(int64_t o, int32_t def) {
  return jc_optint_isPresent(o) ? *(int32_t *)((char *)(intptr_t)o + 8) : def;
}

int64_t jc_intstream_maxopt(int64_t o) {
  jc_list *l = stream_list(o);
  if (l->size == 0) return optional_int_new(0, 0);
  int32_t best = (int32_t)jc_unbox(l->elems[0]);
  for (int32_t i = 1; i < l->size; i++) {
    int32_t v = (int32_t)jc_unbox(l->elems[i]);
    if (v > best) best = v;
  }
  return optional_int_new(best, 1);
}

int64_t jc_intstream_minopt(int64_t o) {
  jc_list *l = stream_list(o);
  if (l->size == 0) return optional_int_new(0, 0);
  int32_t best = (int32_t)jc_unbox(l->elems[0]);
  for (int32_t i = 1; i < l->size; i++) {
    int32_t v = (int32_t)jc_unbox(l->elems[i]);
    if (v < best) best = v;
  }
  return optional_int_new(best, 1);
}

int32_t jc_intstream_sum(int64_t o) {
  jc_list *l = stream_list(o);
  uint32_t acc = 0;
  for (int32_t i = 0; i < l->size; i++) acc += (uint32_t)(int32_t)jc_unbox(l->elems[i]);
  return (int32_t)acc;
}

int32_t jc_intstream_max(int64_t o) {
  jc_list *l = stream_list(o);
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "empty stream");
  }
  int32_t best = (int32_t)jc_unbox(l->elems[0]);
  for (int32_t i = 1; i < l->size; i++) {
    int32_t v = (int32_t)jc_unbox(l->elems[i]);
    if (v > best) best = v;
  }
  return best;
}

int32_t jc_intstream_min(int64_t o) {
  jc_list *l = stream_list(o);
  if (l->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "empty stream");
  }
  int32_t best = (int32_t)jc_unbox(l->elems[0]);
  for (int32_t i = 1; i < l->size; i++) {
    int32_t v = (int32_t)jc_unbox(l->elems[i]);
    if (v < best) best = v;
  }
  return best;
}

int64_t jc_intstream_boxed(int64_t o) { return jc_stream_new(stream_of(o)->list, 0); }

int64_t jc_intstream_toArray(int64_t o) {
  jc_list *l = stream_list(o);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[I"), l->size, 4);
  int32_t *data = (int32_t *)a->data;
  for (int32_t i = 0; i < l->size; i++) data[i] = (int32_t)jc_unbox(l->elems[i]);
  return (int64_t)(intptr_t)a;
}

int64_t jc_intstream_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t *data = (int32_t *)a->data;
  int64_t list = new_list_obj();
  for (int32_t i = 0; i < a->length; i++) jc_list_add(list, jc_box(g_integer, data[i]));
  return jc_stream_new(list, 1);
}

/* ------------------------------- W4 interface-typed collection dispatch */

/* coll_kind lets Collection/Set/Queue call sites reach the right native
 * container when the variable is typed as an interface. */
static int32_t coll_kind(int64_t o) {
  if (o == 0) jc_throw_null();
  const char *n = jc_class_of(o)->name;
  if (strcmp(n, "java/util/Set") == 0 || strcmp(n, "java/util/HashSet") == 0 ||
      strcmp(n, "java/util/LinkedHashSet") == 0 ||
      strcmp(n, "java/util/concurrent/CopyOnWriteArraySet") == 0 ||
      strcmp(n, "java/util/concurrent/ConcurrentSkipListSet") == 0) return 1;
  if (strcmp(n, "java/util/TreeSet") == 0) return 2;
  if (strcmp(n, "java/util/PriorityQueue") == 0) return 3;
  if (strcmp(n, "java/util/concurrent/LinkedTransferQueue") == 0) return 4;
  if (strcmp(n, "java/util/concurrent/DelayQueue") == 0) return 5;
  return 0;
}

int32_t jc_coll_size(int64_t o) {
  switch (coll_kind(o)) {
    case 1: return jc_set_size(o);
    case 2: return jc_treeset_size(o);
    case 3: return jc_pq_size(o);
    case 4: return jc_ltq_size(o);
    case 5: return jc_delay_size(o);
  }
  return jc_list_size(o);
}

int32_t jc_coll_isEmpty(int64_t o) {
  switch (coll_kind(o)) {
    case 1: return jc_set_isEmpty(o);
    case 2: return jc_treeset_isEmpty(o);
    case 3: return jc_pq_isEmpty(o);
    case 4: return jc_ltq_isEmpty(o);
    case 5: return jc_delay_isEmpty(o);
  }
  return jc_list_isEmpty(o);
}

int32_t jc_coll_add(int64_t o, int64_t v) {
  switch (coll_kind(o)) {
    case 1: return jc_set_add(o, v);
    case 2: return jc_treeset_add(o, v);
    case 3: return jc_pq_add(o, v);
    case 4: return jc_ltq_add(o, v);
    case 5: return jc_delay_add(o, v);
  }
  return jc_list_add(o, v);
}

int32_t jc_coll_contains(int64_t o, int64_t v) {
  switch (coll_kind(o)) {
    case 1: return jc_set_contains(o, v);
    case 2: return jc_treeset_contains(o, v);
    case 3: return jc_pq_contains(o, v);
    case 4: return jc_ltq_contains(o, v);
    case 5: return jc_delay_contains(o, v);
  }
  return jc_list_contains(o, v);
}

int32_t jc_coll_remove_obj(int64_t o, int64_t v) {
  switch (coll_kind(o)) {
    case 1: return jc_set_remove(o, v);
    case 2: return jc_treeset_remove(o, v);
    case 3: return jc_pq_remove_obj(o, v);
    case 4: return jc_ltq_remove(o, v);
    case 5: return jc_delay_remove(o, v);
  }
  return jc_list_remove_obj(o, v);
}

void jc_coll_clear(int64_t o) {
  switch (coll_kind(o)) {
    case 1:
      jc_set_clear(o);
      return;
    case 2:
      jc_map_clear(treeset_map(o));
      return;
    case 3:
      jc_pq_clear(o);
      return;
    case 4:
      jc_ltq_clear(o);
      return;
    case 5:
      jc_delay_clear(o);
      return;
  }
  jc_list_clear(o);
}

int64_t jc_coll_iterator(int64_t o) {
  switch (coll_kind(o)) {
    case 1: return jc_set_iterator(o);
    case 2: return jc_treeset_iterator(o);
    case 3: return jc_pq_iterator(o);
    case 4: return jc_ltq_iterator(o);
    case 5: return jc_delay_iterator(o);
  }
  return jc_list_iterator(o);
}

int64_t jc_coll_to_array(int64_t o, int64_t arr) {
  int32_t k = coll_kind(o);
  if (k != 0) {
    int64_t list = new_list_obj();
    if (k == 3) {
      for (int32_t i = 0; i < jc_pq_size(o); i++) jc_list_add(list, ((jc_list *)(intptr_t)o)->elems[i]);
    } else {
      int64_t it = jc_coll_iterator(o);
      while (jc_iter_hasNext(it)) jc_list_add(list, jc_iter_next(it));
    }
    return jc_list_to_array(list, arr);
  }
  return jc_list_to_array(o, arr);
}

int64_t jc_coll_to_string(int64_t o) {
  switch (coll_kind(o)) {
    case 1: return jc_set_to_string(o);
    case 2: return jc_treeset_to_string(o);
    case 3: return jc_pq_to_string(o);
    case 4: return jc_ltq_to_string(o);
    case 5: return jc_delay_to_string(o);
  }
  return jc_list_to_string(o);
}

int64_t jc_coll_peek(int64_t o) {
  int32_t k = coll_kind(o);
  if (k == 3) return jc_pq_peek(o);
  if (k == 4) return jc_ltq_peek(o);
  if (k == 5) return jc_delay_peek(o);
  return jc_list_peek_first(o);
}

int64_t jc_coll_poll(int64_t o) {
  int32_t k = coll_kind(o);
  if (k == 3) return jc_pq_poll(o);
  if (k == 4) return jc_ltq_poll(o);
  if (k == 5) return jc_delay_poll(o);
  return jc_list_poll(o);
}

int64_t jc_coll_element(int64_t o) {
  if (coll_kind(o) == 4) {
    int64_t v = jc_ltq_peek(o);
    if (v == 0) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    return v;
  }
  if (coll_kind(o) == 5) {
    int64_t v = jc_delay_peek(o);
    if (v == 0) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    return v;
  }
  if (coll_kind(o) == 3) {
    int64_t v = jc_pq_peek(o);
    if (v == 0) {
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  return jc_list_get_first(o);
}

int64_t jc_coll_remove_head(int64_t o) {
  if (coll_kind(o) == 4) {
    int64_t v = jc_ltq_poll(o);
    if (v == 0) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    return v;
  }
  if (coll_kind(o) == 5) {
    int64_t v = jc_delay_poll(o);
    if (v == 0) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    return v;
  }
  if (coll_kind(o) == 3) {
    int64_t v = jc_pq_poll(o);
    if (v == 0) {
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  return jc_list_remove_first(o);
}

/* ================================================ W2 collection utilities */

static pthread_mutex_t g_cow_lock = PTHREAD_MUTEX_INITIALIZER;

static int32_t is_cow_list_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/concurrent/CopyOnWriteArrayList") == 0;
}

static int32_t is_cow_set_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/concurrent/CopyOnWriteArraySet") == 0;
}

static int32_t is_treeset_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/TreeSet") == 0;
}

static int32_t is_skipset_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/concurrent/ConcurrentSkipListSet") == 0;
}

static int32_t is_skipmap_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/concurrent/ConcurrentSkipListMap") == 0;
}

static int64_t new_arraylist_obj(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(g_list_class);
  jc_list_init(o);
  return o;
}

/* ---------------------------- CopyOnWriteArrayList */

static int64_t cow_list_snapshot_locked(jc_list *l) {
  int64_t snap = new_arraylist_obj();
  jc_list *s = (jc_list *)(intptr_t)snap;
  if (l->size > 0) {
    jc_list_ensure(snap, l->size);
    memcpy(s->elems, l->elems, sizeof(int64_t) * (size_t)l->size);
    s->size = l->size;
  }
  return snap;
}

int64_t jc_cow_list_snapshot(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int64_t snap = cow_list_snapshot_locked(l);
  pthread_mutex_unlock(&g_cow_lock);
  return snap;
}

void jc_cow_list_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  l->size = 0;
  l->cap = 0;
  l->elems = NULL;
  pthread_mutex_unlock(&g_cow_lock);
}

void jc_cow_list_init_coll(int64_t o, int64_t coll) {
  jc_cow_list_init(o);
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  if (s->size > 0) {
    l->elems = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)s->size);
    memcpy(l->elems, s->elems, sizeof(int64_t) * (size_t)s->size);
    l->size = s->size;
    l->cap = s->size;
  }
  pthread_mutex_unlock(&g_cow_lock);
}

void jc_cow_list_init_array(int64_t o, int64_t arr) {
  jc_cow_list_init(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) jc_cow_list_add(o, ((int64_t *)a->data)[i]);
}

static int32_t cow_index_of_locked(jc_list *l, int64_t v) {
  for (int32_t i = 0; i < l->size; i++) {
    if (key_equals(l->elems[i], v)) return i;
  }
  return -1;
}

static void cow_list_append_locked(jc_list *l, int64_t v) {
  int32_t ncap = l->size + 1;
  if (ncap < 8) ncap = 8;
  int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
  if (l->size) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)l->size);
  ne[l->size] = v;
  l->elems = ne;
  l->size++;
  l->cap = ncap;
}

static void cow_list_insert_locked(jc_list *l, int32_t i, int64_t v) {
  if (i < 0 || i > l->size) jc_throw_aioobe();
  int32_t ncap = l->size + 1;
  if (ncap < 8) ncap = 8;
  int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
  if (i > 0) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)i);
  ne[i] = v;
  if (i < l->size) memcpy(ne + i + 1, l->elems + i, sizeof(int64_t) * (size_t)(l->size - i));
  l->elems = ne;
  l->size++;
  l->cap = ncap;
}

int32_t jc_cow_list_add(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  cow_list_append_locked(l, v);
  pthread_mutex_unlock(&g_cow_lock);
  return 1;
}

int32_t jc_cow_list_add_if_absent(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t ok = cow_index_of_locked(l, v) < 0;
  if (ok) cow_list_append_locked(l, v);
  pthread_mutex_unlock(&g_cow_lock);
  return ok;
}

void jc_cow_list_add_at(int64_t o, int32_t i, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  cow_list_insert_locked(l, i, v);
  pthread_mutex_unlock(&g_cow_lock);
}

int64_t jc_cow_list_set(int64_t o, int32_t i, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  if (i < 0 || i >= l->size) { pthread_mutex_unlock(&g_cow_lock); jc_throw_aioobe(); }
  int32_t cap = l->cap > 0 ? l->cap : (l->size > 0 ? l->size : 1);
  int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  if (l->size) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)l->size);
  int64_t old = ne[i];
  ne[i] = v;
  l->elems = ne;
  l->cap = cap;
  pthread_mutex_unlock(&g_cow_lock);
  return old;
}

int64_t jc_cow_list_get(int64_t o, int32_t i) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  if (i < 0 || i >= l->size) { pthread_mutex_unlock(&g_cow_lock); jc_throw_aioobe(); }
  int64_t v = l->elems[i];
  pthread_mutex_unlock(&g_cow_lock);
  return v;
}

int64_t jc_cow_list_remove_at(int64_t o, int32_t i) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  if (i < 0 || i >= l->size) { pthread_mutex_unlock(&g_cow_lock); jc_throw_aioobe(); }
  int64_t old = l->elems[i];
  int32_t nsize = l->size - 1;
  int32_t ncap = nsize > 0 ? nsize : 0;
  int64_t *ne = nsize > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap) : NULL;
  if (i > 0) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)i);
  if (i < nsize) memcpy(ne + i, l->elems + i + 1, sizeof(int64_t) * (size_t)(nsize - i));
  l->elems = ne;
  l->size = nsize;
  l->cap = ncap;
  pthread_mutex_unlock(&g_cow_lock);
  return old;
}

int32_t jc_cow_list_remove_obj(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t i = cow_index_of_locked(l, v);
  if (i < 0) { pthread_mutex_unlock(&g_cow_lock); return 0; }
  int32_t nsize = l->size - 1;
  int64_t *ne = nsize > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nsize) : NULL;
  if (i > 0) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)i);
  if (i < nsize) memcpy(ne + i, l->elems + i + 1, sizeof(int64_t) * (size_t)(nsize - i));
  l->elems = ne;
  l->size = nsize;
  l->cap = nsize;
  pthread_mutex_unlock(&g_cow_lock);
  return 1;
}

int32_t jc_cow_list_addAll(int64_t o, int64_t coll) {
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  if (s->size == 0) return 0;
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t total = l->size + s->size;
  int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)total);
  if (l->size) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)l->size);
  memcpy(ne + l->size, s->elems, sizeof(int64_t) * (size_t)s->size);
  l->elems = ne;
  l->size = total;
  l->cap = total;
  pthread_mutex_unlock(&g_cow_lock);
  return 1;
}

int32_t jc_cow_list_addAll_at(int64_t o, int32_t i, int64_t coll) {
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  if (i < 0 || i > l->size) { pthread_mutex_unlock(&g_cow_lock); jc_throw_aioobe(); }
  if (s->size > 0) {
    int32_t total = l->size + s->size;
    int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)total);
    if (i > 0) memcpy(ne, l->elems, sizeof(int64_t) * (size_t)i);
    memcpy(ne + i, s->elems, sizeof(int64_t) * (size_t)s->size);
    if (i < l->size) memcpy(ne + i + s->size, l->elems + i, sizeof(int64_t) * (size_t)(l->size - i));
    l->elems = ne;
    l->size = total;
    l->cap = total;
  }
  pthread_mutex_unlock(&g_cow_lock);
  return s->size > 0;
}

int32_t jc_cow_list_addAllAbsent(int64_t o, int64_t coll) {
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  jc_list *l = (jc_list *)(intptr_t)o;
  int32_t added = 0;
  pthread_mutex_lock(&g_cow_lock);
  int32_t cap = l->size + s->size;
  int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(cap > 0 ? cap : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < l->size; i++) ne[n++] = l->elems[i];
  for (int32_t i = 0; i < s->size; i++) {
    int32_t found = 0;
    for (int32_t j = 0; j < n; j++) if (key_equals(ne[j], s->elems[i])) { found = 1; break; }
    if (!found) { ne[n++] = s->elems[i]; added++; }
  }
  if (added > 0) {
    l->elems = ne;
    l->size = n;
    l->cap = cap;
  }
  pthread_mutex_unlock(&g_cow_lock);
  return added;
}

int32_t jc_cow_list_removeAll(int64_t o, int64_t coll) {
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int64_t *ne = l->size > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)l->size) : NULL;
  int32_t n = 0;
  for (int32_t i = 0; i < l->size; i++) {
    int32_t found = 0;
    for (int32_t j = 0; j < s->size; j++) if (key_equals(l->elems[i], s->elems[j])) { found = 1; break; }
    if (!found) ne[n++] = l->elems[i];
  }
  int32_t changed = n != l->size;
  if (changed) {
    l->elems = ne;
    l->size = n;
    l->cap = n;
  }
  pthread_mutex_unlock(&g_cow_lock);
  return changed;
}

int32_t jc_cow_list_retainAll(int64_t o, int64_t coll) {
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int64_t *ne = l->size > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)l->size) : NULL;
  int32_t n = 0;
  for (int32_t i = 0; i < l->size; i++) {
    int32_t found = 0;
    for (int32_t j = 0; j < s->size; j++) if (key_equals(l->elems[i], s->elems[j])) { found = 1; break; }
    if (found) ne[n++] = l->elems[i];
  }
  int32_t changed = n != l->size;
  if (changed) {
    l->elems = ne;
    l->size = n;
    l->cap = n;
  }
  pthread_mutex_unlock(&g_cow_lock);
  return changed;
}

int32_t jc_cow_list_containsAll(int64_t o, int64_t coll) {
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t all = 1;
  for (int32_t i = 0; i < s->size && all; i++) {
    if (cow_index_of_locked(l, s->elems[i]) < 0) all = 0;
  }
  pthread_mutex_unlock(&g_cow_lock);
  return all;
}

int32_t jc_cow_list_size(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t n = l->size;
  pthread_mutex_unlock(&g_cow_lock);
  return n;
}

int32_t jc_cow_list_isEmpty(int64_t o) { return jc_cow_list_size(o) == 0; }

int32_t jc_cow_list_contains(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t found = cow_index_of_locked(l, v) >= 0;
  pthread_mutex_unlock(&g_cow_lock);
  return found;
}

int32_t jc_cow_list_indexOf(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t idx = cow_index_of_locked(l, v);
  pthread_mutex_unlock(&g_cow_lock);
  return idx;
}

int32_t jc_cow_list_lastIndexOf(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  int32_t idx = -1;
  for (int32_t i = l->size - 1; i >= 0; i--) {
    if (key_equals(l->elems[i], v)) { idx = i; break; }
  }
  pthread_mutex_unlock(&g_cow_lock);
  return idx;
}

int64_t jc_cow_list_to_array(int64_t o, int64_t arr) {
  int64_t snap = jc_cow_list_snapshot(o);
  return jc_list_to_array(snap, arr);
}

void jc_cow_list_clear(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)o;
  pthread_mutex_lock(&g_cow_lock);
  l->size = 0;
  l->cap = 0;
  l->elems = NULL;
  pthread_mutex_unlock(&g_cow_lock);
}

int64_t jc_cow_list_iterator(int64_t o) {
  return jc_list_iterator(jc_cow_list_snapshot(o));
}

int64_t jc_cow_list_to_string(int64_t o) {
  int64_t snap = jc_cow_list_snapshot(o);
  return jc_list_to_string(snap);
}

/* ---------------------------- CopyOnWriteArraySet */

static int64_t cow_set_list(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  if (list == 0) jc_throw_null();
  return list;
}

static void cow_set_make(int64_t o, int64_t coll) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(
      jc_class_for_name("java/util/concurrent/CopyOnWriteArrayList"));
  if (coll != 0) jc_cow_list_init_coll(list, coll); else jc_cow_list_init(list);
  *(int64_t *)((char *)(intptr_t)o + 8) = list;
}

void jc_cow_set_init(int64_t o) {
  if (o == 0) jc_throw_null();
  cow_set_make(o, 0);
}

void jc_cow_set_init_coll(int64_t o, int64_t coll) {
  if (o == 0) jc_throw_null();
  if (coll == 0) jc_throw_null();
  cow_set_make(o, coll);
}

int32_t jc_cow_set_add(int64_t o, int64_t v) {
  return jc_cow_list_add_if_absent(cow_set_list(o), v);
}

int32_t jc_cow_set_remove(int64_t o, int64_t v) {
  return jc_cow_list_remove_obj(cow_set_list(o), v);
}

int32_t jc_cow_set_contains(int64_t o, int64_t v) {
  return jc_cow_list_contains(cow_set_list(o), v);
}

int32_t jc_cow_set_size(int64_t o) { return jc_cow_list_size(cow_set_list(o)); }
int32_t jc_cow_set_isEmpty(int64_t o) { return jc_cow_list_isEmpty(cow_set_list(o)); }
void jc_cow_set_clear(int64_t o) { jc_cow_list_clear(cow_set_list(o)); }
int64_t jc_cow_set_iterator(int64_t o) { return jc_cow_list_iterator(cow_set_list(o)); }
int64_t jc_cow_set_to_string(int64_t o) { return jc_cow_list_to_string(cow_set_list(o)); }

int32_t jc_cow_set_removeAll(int64_t o, int64_t coll) {
  return jc_cow_list_removeAll(cow_set_list(o), coll);
}
int32_t jc_cow_set_retainAll(int64_t o, int64_t coll) {
  return jc_cow_list_retainAll(cow_set_list(o), coll);
}
int32_t jc_cow_set_containsAll(int64_t o, int64_t coll) {
  return jc_cow_list_containsAll(cow_set_list(o), coll);
}
int32_t jc_cow_set_addAll(int64_t o, int64_t coll) {
  if (coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  int32_t added = 0;
  for (int32_t i = 0; i < s->size; i++) added += jc_cow_set_add(o, s->elems[i]);
  return added > 0;
}

int32_t jc_cow_set_addAllAbsent(int64_t o, int64_t coll) { return jc_cow_set_addAll(o, coll); }

/* ---------------------------- ConcurrentSkipListMap */

static pthread_mutex_t g_skip_lock = PTHREAD_MUTEX_INITIALIZER;

static int64_t skipmap_make_entry(int32_t aux, int64_t k, int64_t v) {
  JcEntry *e = (JcEntry *)GC_MALLOC(sizeof(JcEntry));
  e->key = k;
  e->value = v;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Map$Entry"));
  *(JcEntry **)((char *)o + 8) = e;
  (void)aux;
  return (int64_t)(intptr_t)o;
}

void jc_skipmap_init_cmp(int64_t o, int64_t cmp) {
  if (o == 0) jc_throw_null();
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  tree_reset(t, cmp);
}

void jc_skipmap_init(int64_t o) { jc_skipmap_init_cmp(o, 0); }

int64_t jc_skipmap_put(int64_t o, int64_t k, int64_t v) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t old = jc_tree_put(o, k, v);
  pthread_mutex_unlock(&g_skip_lock);
  return old;
}

int64_t jc_skipmap_get(int64_t o, int64_t k) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t v = jc_tree_get(o, k);
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}

int64_t jc_skipmap_get_or(int64_t o, int64_t k, int64_t def) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t v = jc_tree_get_or(o, k, def);
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}

int64_t jc_skipmap_putIfAbsent(int64_t o, int64_t k, int64_t v) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t at = tree_search(t, k);
  int64_t old = 0;
  if (at >= 0) old = t->vals[at];
  else jc_tree_put(o, k, v);
  pthread_mutex_unlock(&g_skip_lock);
  return old;
}

int64_t jc_skipmap_remove(int64_t o, int64_t k) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t old = jc_tree_remove(o, k);
  pthread_mutex_unlock(&g_skip_lock);
  return old;
}

int32_t jc_skipmap_remove_kv(int64_t o, int64_t k, int64_t v) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t at = tree_search(t, k);
  int32_t ok = 0;
  if (at >= 0 && key_equals(t->vals[at], v)) {
    jc_tree_remove(o, k);
    ok = 1;
  }
  pthread_mutex_unlock(&g_skip_lock);
  return ok;
}

int32_t jc_skipmap_contains(int64_t o, int64_t k) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int32_t yes = jc_tree_contains(o, k);
  pthread_mutex_unlock(&g_skip_lock);
  return yes;
}

int32_t jc_skipmap_contains_value(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t yes = 0;
  for (int32_t i = 0; i < t->size; i++) {
    if (key_equals(t->vals[i], v)) { yes = 1; break; }
  }
  pthread_mutex_unlock(&g_skip_lock);
  return yes;
}

int64_t jc_skipmap_replace(int64_t o, int64_t k, int64_t v) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t at = tree_search(t, k);
  int64_t old = 0;
  if (at >= 0) {
    old = t->vals[at];
    jc_tree_put(o, k, v);
  }
  pthread_mutex_unlock(&g_skip_lock);
  return old;
}

int32_t jc_skipmap_replace_kvv(int64_t o, int64_t k, int64_t expect, int64_t v) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t at = tree_search(t, k);
  int32_t ok = 0;
  if (at >= 0 && key_equals(t->vals[at], expect)) {
    jc_tree_put(o, k, v);
    ok = 1;
  }
  pthread_mutex_unlock(&g_skip_lock);
  return ok;
}

int32_t jc_skipmap_size(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int32_t n = ((jc_treemap *)(intptr_t)o)->size;
  pthread_mutex_unlock(&g_skip_lock);
  return n;
}

int32_t jc_skipmap_isEmpty(int64_t o) { return jc_skipmap_size(o) == 0; }

void jc_skipmap_clear(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_tree_clear(o);
  pthread_mutex_unlock(&g_skip_lock);
}

int64_t jc_skipmap_comparator(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((jc_treemap *)(intptr_t)o)->cmp;
}

int64_t jc_skipmap_firstKey(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t k = jc_tree_firstKey(o);
  pthread_mutex_unlock(&g_skip_lock);
  return k;
}

int64_t jc_skipmap_lastKey(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t k = jc_tree_lastKey(o);
  pthread_mutex_unlock(&g_skip_lock);
  return k;
}

static int64_t skipmap_find_key_locked(jc_treemap *t, int64_t k, int32_t mode) {
  /* mode: 0 ceiling >=, 1 floor <=, 2 higher >, 3 lower < */
  int64_t result = 0;
  for (int32_t i = 0; i < t->size; i++) {
    int32_t c = tree_compare(t, t->keys[i], k);
    if (mode == 0 && c >= 0) return t->keys[i];
    if (mode == 2 && c > 0) return t->keys[i];
    if ((mode == 1 && c <= 0) || (mode == 3 && c < 0)) result = t->keys[i];
  }
  return result;
}

int64_t jc_skipmap_ceilingKey(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 0);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}
int64_t jc_skipmap_floorKey(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 1);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}
int64_t jc_skipmap_higherKey(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 2);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}
int64_t jc_skipmap_lowerKey(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 3);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

static int64_t skipmap_find_entry_locked(jc_treemap *t, int64_t k, int32_t mode) {
  int64_t key = skipmap_find_key_locked(t, k, mode);
  if (key == 0) return 0;
  int32_t at = tree_search(t, key);
  return skipmap_make_entry(0, key, t->vals[at]);
}

int64_t jc_skipmap_ceilingEntry(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_entry_locked((jc_treemap *)(intptr_t)o, k, 0);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}
int64_t jc_skipmap_floorEntry(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_entry_locked((jc_treemap *)(intptr_t)o, k, 1);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}
int64_t jc_skipmap_higherEntry(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_entry_locked((jc_treemap *)(intptr_t)o, k, 2);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}
int64_t jc_skipmap_lowerEntry(int64_t o, int64_t k) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_entry_locked((jc_treemap *)(intptr_t)o, k, 3);
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_firstEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int64_t r = t->size > 0 ? skipmap_make_entry(0, t->keys[0], t->vals[0]) : 0;
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_lastEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int64_t r = t->size > 0 ? skipmap_make_entry(0, t->keys[t->size - 1], t->vals[t->size - 1]) : 0;
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_pollFirstEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int64_t r = 0;
  if (t->size > 0) {
    r = skipmap_make_entry(0, t->keys[0], t->vals[0]);
    jc_tree_remove(o, t->keys[0]);
  }
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_pollLastEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int64_t r = 0;
  if (t->size > 0) {
    r = skipmap_make_entry(0, t->keys[t->size - 1], t->vals[t->size - 1]);
    jc_tree_remove(o, t->keys[t->size - 1]);
  }
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

static int64_t skipmap_make_set_view(int64_t owner, int32_t kind) {
  jc_class *k = jc_class_for_name("java/util/Set");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = kind;
  it->idx = 0;
  it->owner = owner;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

static int64_t skipmap_range_obj_locked(jc_treemap *src, int32_t toggle_desc,
                                        int32_t hasFrom, int64_t from, int32_t fromInc,
                                        int32_t hasTo, int64_t to, int32_t toInc) {
  int64_t obj = (int64_t)(intptr_t)jc_alloc(
      jc_class_for_name("java/util/concurrent/ConcurrentSkipListMap"));
  jc_treemap *dst = (jc_treemap *)(intptr_t)obj;
  tree_reset(dst, src->cmp);
  dst->desc = src->desc ^ toggle_desc;
  for (int32_t i = 0; i < src->size; i++) {
    int64_t k = src->keys[i];
    if (hasFrom) {
      int32_t c = tree_compare(src, k, from);
      if (c < 0 || (c == 0 && !fromInc)) continue;
    }
    if (hasTo) {
      int32_t c = tree_compare(src, k, to);
      if (c > 0 || (c == 0 && !toInc)) continue;
    }
    jc_tree_put(obj, k, src->vals[i]);
  }
  return obj;
}

int64_t jc_skipmap_keySet(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t snap = skipmap_range_obj_locked((jc_treemap *)(intptr_t)o, 0, 0, 0, 0, 0, 0, 0);
  pthread_mutex_unlock(&g_skip_lock);
  return skipmap_make_set_view(snap, 1);
}

int64_t jc_skipmap_entrySet(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t snap = skipmap_range_obj_locked((jc_treemap *)(intptr_t)o, 0, 0, 0, 0, 0, 0, 0);
  pthread_mutex_unlock(&g_skip_lock);
  return skipmap_make_set_view(snap, 2);
}

int64_t jc_skipmap_values(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t list = new_arraylist_obj();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  for (int32_t i = 0; i < t->size; i++) jc_list_add(list, t->vals[i]);
  pthread_mutex_unlock(&g_skip_lock);
  return list;
}

int64_t jc_skipmap_to_string(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t n = t->size;
  int64_t *ks = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int64_t *vs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) {
    memcpy(ks, t->keys, sizeof(int64_t) * (size_t)n);
    memcpy(vs, t->vals, sizeof(int64_t) * (size_t)n);
  }
  pthread_mutex_unlock(&g_skip_lock);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < n; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, ks[i]);
    jc_sb_append_char(sb, '=');
    jc_sb_append_obj(sb, vs[i]);
  }
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}

void jc_skipmap_putAll(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  int64_t set = jc_map_keySet(other);
  int64_t it = jc_set_iterator(set);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(other, k);
    jc_skipmap_put(o, k, v);
  }
}

void jc_skipmap_forEach(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t n = t->size;
  int64_t *ks = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int64_t *vs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) {
    memcpy(ks, t->keys, sizeof(int64_t) * (size_t)n);
    memcpy(vs, t->vals, sizeof(int64_t) * (size_t)n);
  }
  pthread_mutex_unlock(&g_skip_lock);
  for (int32_t i = 0; i < n; i++) map_call_biconsumer(fn, ks[i], vs[i]);
}

void jc_skipmap_replaceAll(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t n = t->size;
  int64_t *ks = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int64_t *vs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) {
    memcpy(ks, t->keys, sizeof(int64_t) * (size_t)n);
    memcpy(vs, t->vals, sizeof(int64_t) * (size_t)n);
  }
  pthread_mutex_unlock(&g_skip_lock);
  for (int32_t i = 0; i < n; i++) vs[i] = map_call_bifn(fn, ks[i], vs[i]);
  pthread_mutex_lock(&g_skip_lock);
  for (int32_t i = 0; i < n; i++) jc_tree_put(o, ks[i], vs[i]);
  pthread_mutex_unlock(&g_skip_lock);
}

int64_t jc_skipmap_computeIfAbsent(int64_t o, int64_t k, int64_t fn) {
  int64_t old = jc_skipmap_get(o, k);
  if (old != 0) return old;
  int64_t v = map_call_fn1(fn, k);
  if (v == 0) return 0;
  return jc_skipmap_putIfAbsent(o, k, v) ? jc_skipmap_get(o, k) : v;
}

int64_t jc_skipmap_computeIfPresent(int64_t o, int64_t k, int64_t fn) {
  int64_t old = jc_skipmap_get(o, k);
  if (old == 0) return 0;
  int64_t v = map_call_bifn(fn, k, old);
  if (v == 0) {
    jc_skipmap_remove_kv(o, k, old);
    return 0;
  }
  jc_skipmap_put(o, k, v);
  return v;
}

int64_t jc_skipmap_compute(int64_t o, int64_t k, int64_t fn) {
  int64_t old = jc_skipmap_get(o, k);
  int64_t v = map_call_bifn(fn, k, old);
  if (v == 0) jc_skipmap_remove(o, k); else jc_skipmap_put(o, k, v);
  return v;
}

int64_t jc_skipmap_merge(int64_t o, int64_t k, int64_t v, int64_t fn) {
  int64_t old = jc_skipmap_get(o, k);
  if (old == 0) {
    if (v != 0) jc_skipmap_put(o, k, v);
    return v;
  }
  int64_t nv = map_call_bifn(fn, old, v);
  if (nv == 0) jc_skipmap_remove(o, k); else jc_skipmap_put(o, k, nv);
  return nv;
}

int64_t jc_skipmap_descendingMap(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *src = (jc_treemap *)(intptr_t)o;
  int64_t obj = (int64_t)(intptr_t)jc_alloc(
      jc_class_for_name("java/util/concurrent/ConcurrentSkipListMap"));
  jc_treemap *dst = (jc_treemap *)(intptr_t)obj;
  tree_reset(dst, src->cmp);
  dst->desc = !src->desc;
  for (int32_t i = 0; i < src->size; i++) jc_tree_put(obj, src->keys[i], src->vals[i]);
  pthread_mutex_unlock(&g_skip_lock);
  return obj;
}

int64_t jc_skipmap_descendingKeySet(int64_t o) {
  int64_t d = jc_skipmap_descendingMap(o);
  return jc_skipmap_keySet(d);
}

int64_t jc_skipmap_headMap(int64_t o, int64_t to, int32_t inclusive) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t obj = skipmap_range_obj_locked((jc_treemap *)(intptr_t)o, 0,
                                         0, 0, 0, 1, to, inclusive);
  pthread_mutex_unlock(&g_skip_lock);
  return obj;
}

int64_t jc_skipmap_tailMap(int64_t o, int64_t from, int32_t inclusive) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t obj = skipmap_range_obj_locked((jc_treemap *)(intptr_t)o, 0,
                                         1, from, inclusive, 0, 0, 0);
  pthread_mutex_unlock(&g_skip_lock);
  return obj;
}

int64_t jc_skipmap_subMap(int64_t o, int64_t from, int32_t fromInc, int64_t to, int32_t toInc) {
  pthread_mutex_lock(&g_skip_lock);
  int64_t obj = skipmap_range_obj_locked((jc_treemap *)(intptr_t)o, 0,
                                         1, from, fromInc, 1, to, toInc);
  pthread_mutex_unlock(&g_skip_lock);
  return obj;
}

/* ---------------------------- ConcurrentSkipListSet */

static int64_t skipset_map(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t m = *(int64_t *)((char *)(intptr_t)o + 8);
  if (m == 0) jc_throw_null();
  return m;
}

void jc_skipset_init_cmp(int64_t o, int64_t cmp) {
  if (o == 0) jc_throw_null();
  int64_t m = (int64_t)(intptr_t)jc_alloc(
      jc_class_for_name("java/util/concurrent/ConcurrentSkipListMap"));
  jc_skipmap_init_cmp(m, cmp);
  *(int64_t *)((char *)(intptr_t)o + 8) = m;
}

void jc_skipset_init(int64_t o) { jc_skipset_init_cmp(o, 0); }

void jc_skipset_init_coll(int64_t o, int64_t coll) {
  jc_skipset_init(o);
  if (coll == 0) jc_throw_null();
  int64_t src = coll_to_list(coll);
  jc_list *s = (jc_list *)(intptr_t)src;
  for (int32_t i = 0; i < s->size; i++) jc_skipset_add(o, s->elems[i]);
}

int32_t jc_skipset_add(int64_t o, int64_t v) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  int32_t had = jc_tree_contains(m, v);
  if (!had) jc_tree_put(m, v, 1);
  pthread_mutex_unlock(&g_skip_lock);
  return had ? 0 : 1;
}

int32_t jc_skipset_remove(int64_t o, int64_t v) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  int32_t had = jc_tree_contains(m, v);
  if (had) jc_tree_remove(m, v);
  pthread_mutex_unlock(&g_skip_lock);
  return had;
}

int32_t jc_skipset_contains(int64_t o, int64_t v) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  int32_t yes = jc_tree_contains(m, v);
  pthread_mutex_unlock(&g_skip_lock);
  return yes;
}

int32_t jc_skipset_size(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  int32_t n = ((jc_treemap *)(intptr_t)m)->size;
  pthread_mutex_unlock(&g_skip_lock);
  return n;
}
int32_t jc_skipset_isEmpty(int64_t o) { return jc_skipset_size(o) == 0; }

void jc_skipset_clear(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_tree_clear(m);
  pthread_mutex_unlock(&g_skip_lock);
}

int64_t jc_skipset_comparator(int64_t o) {
  return ((jc_treemap *)(intptr_t)skipset_map(o))->cmp;
}
int64_t jc_skipset_first(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  int64_t v = jc_tree_firstKey(m);
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}
int64_t jc_skipset_last(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  int64_t v = jc_tree_lastKey(m);
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}
int64_t jc_skipset_ceiling(int64_t o, int64_t v) { return jc_skipmap_ceilingKey(skipset_map(o), v); }
int64_t jc_skipset_floor(int64_t o, int64_t v) { return jc_skipmap_floorKey(skipset_map(o), v); }
int64_t jc_skipset_higher(int64_t o, int64_t v) { return jc_skipmap_higherKey(skipset_map(o), v); }
int64_t jc_skipset_lower(int64_t o, int64_t v) { return jc_skipmap_lowerKey(skipset_map(o), v); }

int64_t jc_skipset_iterator(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int32_t n = t->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(vals, t->keys, sizeof(int64_t) * (size_t)n);
  pthread_mutex_unlock(&g_skip_lock);
  int64_t list = new_arraylist_obj();
  for (int32_t i = 0; i < n; i++) jc_list_add(list, vals[i]);
  return jc_list_iterator(list);
}

int64_t jc_skipset_descendingIterator(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int32_t n = t->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(vals, t->keys, sizeof(int64_t) * (size_t)n);
  pthread_mutex_unlock(&g_skip_lock);
  int64_t list = new_arraylist_obj();
  for (int32_t i = n - 1; i >= 0; i--) jc_list_add(list, vals[i]);
  return jc_list_iterator(list);
}

int64_t jc_skipset_pollFirst(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int64_t v = 0;
  if (t->size > 0) {
    v = t->keys[0];
    jc_tree_remove(m, v);
  }
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}

int64_t jc_skipset_pollLast(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int64_t v = 0;
  if (t->size > 0) {
    v = t->keys[t->size - 1];
    jc_tree_remove(m, v);
  }
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}

int64_t jc_skipset_to_array(int64_t o, int64_t arr) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int32_t n = t->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(vals, t->keys, sizeof(int64_t) * (size_t)n);
  pthread_mutex_unlock(&g_skip_lock);
  int64_t tmp = new_arraylist_obj();
  for (int32_t i = 0; i < n; i++) jc_list_add(tmp, vals[i]);
  return jc_list_to_array(tmp, arr);
}

int64_t jc_skipset_to_string(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int32_t n = t->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(vals, t->keys, sizeof(int64_t) * (size_t)n);
  pthread_mutex_unlock(&g_skip_lock);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < n; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, vals[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
