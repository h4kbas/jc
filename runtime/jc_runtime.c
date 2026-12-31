/* Minimal Java runtime for jc compiled programs. */
#include "jc.h"
#ifdef JC_DEBUG
extern int64_t jc_jdi_object_toString(int64_t o);
extern int32_t jc_jdi_mirror_hashCode(int64_t o);
extern int32_t jc_jdi_mirror_equals(int64_t a, int64_t b);
extern int32_t jc_jdi_eventset_size(int64_t self);
extern int64_t jc_jdi_eventset_eventIterator(int64_t self);
extern int32_t jc_jdi_eventiter_hasNext(int64_t self);
extern int64_t jc_jdi_eventiter_next(int64_t self);
#endif
#include "jc_big.h"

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
#include <locale.h>
#include <time.h>
#include <wctype.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <process.h>
#else
#include <unistd.h>
#endif

int64_t jc_doc_tree_toString(int64_t);

/* ---------------------------------------------------------------- classes */

static jc_class **g_classes;
static int32_t g_class_count;
static jc_class **g_dyn_classes;
static int32_t g_dyn_count;
static int32_t g_dyn_cap;

/* Bloom filter over every jc_class address.  Instance checks run on every
   non-null reference; rejecting ordinary objects here avoids the old linear
   scan over the entire class table (and runtime registry locks). */
#define JC_CLASS_BLOOM_WORDS 4096
static uint64_t g_class_bloom[JC_CLASS_BLOOM_WORDS];

static inline uint64_t jc_ptr_mix(uint64_t x) {
  x ^= x >> 33;
  x *= 0xff51afd7ed558ccdULL;
  x ^= x >> 33;
  x *= 0xc4ceb9fe1a85ec53ULL;
  x ^= x >> 33;
  return x;
}

void jc_class_ptr_register(void *ptr) {
  if (ptr == NULL) return;
  uint64_t p = (uint64_t)(uintptr_t)ptr;
  uint64_t h1 = jc_ptr_mix(p);
  uint64_t h2 = jc_ptr_mix(p ^ 0x9e3779b97f4a7c15ULL);
  size_t i1 = (size_t)(h1 & (JC_CLASS_BLOOM_WORDS - 1));
  size_t i2 = (size_t)(h2 & (JC_CLASS_BLOOM_WORDS - 1));
  __atomic_fetch_or(&g_class_bloom[i1], 1ULL << ((h1 >> 32) & 63), __ATOMIC_RELEASE);
  __atomic_fetch_or(&g_class_bloom[i2], 1ULL << ((h2 >> 32) & 63), __ATOMIC_RELEASE);
}

static inline int32_t jc_class_bloom_maybe(uint64_t p) {
  uint64_t h1 = jc_ptr_mix(p);
  uint64_t h2 = jc_ptr_mix(p ^ 0x9e3779b97f4a7c15ULL);
  size_t i1 = (size_t)(h1 & (JC_CLASS_BLOOM_WORDS - 1));
  size_t i2 = (size_t)(h2 & (JC_CLASS_BLOOM_WORDS - 1));
  uint64_t w1 = __atomic_load_n(&g_class_bloom[i1], __ATOMIC_ACQUIRE);
  uint64_t w2 = __atomic_load_n(&g_class_bloom[i2], __ATOMIC_ACQUIRE);
  return ((w1 >> ((h1 >> 32) & 63)) & 1) != 0 &&
         ((w2 >> ((h2 >> 32) & 63)) & 1) != 0;
}

void jc_register_classes(jc_class **classes, int32_t count) {
  g_classes = classes;
  g_class_count = count;
  for (int32_t i = 0; i < count; i++) {
    jc_class_ptr_register(classes[i]);
    jc_method_area_register_canonical(classes[i]);
  }
}

static jc_class *dynamic_class_for_name(const char *name) {
  for (int32_t i = 0; i < g_dyn_count; i++) {
    if (strcmp(g_dyn_classes[i]->name, name) == 0) return g_dyn_classes[i];
  }
  return NULL;
}

int32_t jc_loaded_class_count(void) {
  return g_class_count + jc_classloader_runtime_loaded_count();
}

jc_class **jc_runtime_class_list(int32_t *count) {
  if (count != NULL) *count = g_class_count;
  return g_classes;
}

int64_t jc_total_loaded_class_count(void) {
  return (int64_t)g_class_count + jc_classloader_total_loaded_count();
}

int64_t jc_unloaded_class_count(void) {
  return jc_classloader_unloaded_count();
}

jc_class *jc_class_for_name(const char *name) {
  for (int32_t i = 0; i < g_class_count; i++) {
    if (strcmp(g_classes[i]->name, name) == 0) return g_classes[i];
  }
  if (dynamic_class_for_name(name) != NULL) return dynamic_class_for_name(name);
  return jc_dynamic_class_for_name(name);
}

jc_class *jc_intern_array_class(const char *name) {
  if (name == NULL || name[0] != '[') return NULL;
  jc_class *existing = jc_class_for_name(name);
  if (existing != NULL) return existing;
  const char *compDesc = name + 1;
  jc_class *comp = NULL;
  if (compDesc[0] == '[') {
    comp = jc_class_for_name(compDesc);
    if (comp == NULL) comp = jc_intern_array_class(compDesc);
  } else if (compDesc[0] == 'L') {
    const char *end = strchr(compDesc, ';');
    if (end == NULL) return NULL;
    size_t n = (size_t)(end - compDesc - 1);
    char *cname = (char *)GC_MALLOC(n + 1);
    memcpy(cname, compDesc + 1, n);
    cname[n] = 0;
    comp = jc_class_for_name(cname);
  } else if (compDesc[0] != 0 && compDesc[1] == 0) {
    const char *pname = NULL;
    switch (compDesc[0]) {
      case 'Z': pname = "boolean"; break;
      case 'B': pname = "byte"; break;
      case 'C': pname = "char"; break;
      case 'S': pname = "short"; break;
      case 'I': pname = "int"; break;
      case 'J': pname = "long"; break;
      case 'F': pname = "float"; break;
      case 'D': pname = "double"; break;
    }
    if (pname != NULL) comp = jc_class_for_name(pname);
  }
  if (comp == NULL) return NULL;
  int64_t comp_loader = jc_class_effective_loader(comp);
  int32_t per_loader = comp_loader != 0 && comp_loader != jc_classloader_getSystem();
  if (per_loader) {
    jc_class *existing = jc_class_lookup_runtime(comp_loader, name);
    if (existing != NULL) return existing;
  }
  jc_class *k = (jc_class *)GC_MALLOC(sizeof(jc_class));
  memset(k, 0, sizeof *k);
  size_t n = strlen(name);
  char *copy = (char *)GC_MALLOC(n + 1);
  memcpy(copy, name, n + 1);
  k->name = copy;
  k->kind = JC_KIND_ARRAY;
  k->size = (int32_t)sizeof(jc_array);
  k->component = comp;
  k->super = jc_class_for_name("java/lang/Object");
  k->access_flags = 0x0411;
  if (per_loader) {
    jc_class_register_runtime(k, comp_loader);
  } else {
    if (g_dyn_count == g_dyn_cap) {
      int32_t nc = g_dyn_cap ? g_dyn_cap * 2 : 8;
      jc_class **nd = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)nc);
      if (g_dyn_count > 0) memcpy(nd, g_dyn_classes, sizeof(jc_class *) * (size_t)g_dyn_count);
      g_dyn_classes = nd;
      g_dyn_cap = nc;
    }
    g_dyn_classes[g_dyn_count++] = k;
  }
  jc_class_ptr_register(k);
  return k;
}

int32_t jc_is_class_ptr(int64_t p) {
  if (p == 0) return 0;
  if (!jc_class_bloom_maybe((uint64_t)p)) return 0;
  for (int32_t i = 0; i < g_class_count; i++) {
    if ((int64_t)(intptr_t)g_classes[i] == p) return 1;
  }
  if (jc_is_runtime_class_ptr(p) || jc_dynamic_is_class_ptr(p)) return 1;
  for (int32_t i = 0; i < g_dyn_count; i++) {
    if ((int64_t)(intptr_t)g_dyn_classes[i] == p) return 1;
  }
  return 0;
}

static jc_class *g_npe, *g_aioobe, *g_arith, *g_cce, *g_negarr, *g_throwable;
static jc_class *g_sioobe, *g_ase, *g_soe, *g_oom;
static jc_class *g_string, *g_sb, *g_printstream;
static jc_class *g_integer, *g_long, *g_short, *g_byte, *g_floatbox, *g_doublebox, *g_boolean, *g_character;
static jc_class *g_enum;
static jc_class *g_list_class;
static jc_class *g_object;
static jc_class *g_class_class;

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
int64_t jc_pce_toString(int64_t o);
int64_t jc_fd_toString(int64_t o);
int64_t jc_evt_toString(int64_t o);
int64_t jc_pt_toString(int64_t o);
int64_t jc_dim_toString(int64_t o);
int64_t jc_rect_toString(int64_t o);
int64_t jc_acc_bundle_toString(int64_t o);
int64_t jc_acc_states_toString(int64_t o);
int64_t jc_acc_rels_toString(int64_t o);
int64_t jc_big_to_string_of(int64_t o);
int64_t jc_bigdec_to_string_of(int64_t o);
int64_t jc_parsepos_toString(int64_t o);
int64_t jc_fieldpos_toString(int64_t o);
int64_t jc_attr_toString(int64_t o);
int64_t jc_vector_to_string(int64_t o);
int64_t jc_mask_to_string(int64_t o);
int64_t jc_vector_species_to_string(int64_t o);
int64_t jc_vector_op_to_string(int64_t o);
int64_t jc_vector_shape_to_string(int64_t o);
int32_t jc_parsepos_equals(int64_t a, int64_t b);
int32_t jc_fieldpos_equals(int64_t a, int64_t b);
int32_t jc_attr_equals(int64_t a, int64_t b);
int32_t jc_parsepos_hashCode(int64_t o);
int32_t jc_fieldpos_hashCode(int64_t o);
int32_t jc_attr_hashCode(int64_t o);
static jc_string *as_str(int64_t s);
static int64_t boxed_value(jc_object *obj);
static int64_t boxed_normalize(jc_class *k, int64_t v);
static int32_t key_equals(int64_t a, int64_t b);
static int32_t class_hierarchy_has(jc_class *k, const char *name);
static double d_of_bits(int64_t bits);
static int64_t bits_of_d(double d);
static int32_t is_cow_list_obj(int64_t o);
static int32_t is_cow_set_obj(int64_t o);
static int32_t is_treeset_obj(int64_t o);
static int64_t treeset_map(int64_t o);
static int32_t is_skipset_obj(int64_t o);
static int32_t is_skipmap_obj(int64_t o);
static int32_t skipmap_is_desc_class(int64_t o);
static void class_display_name(const char *name, char *out, size_t cap);
void jc_spliterator_sink_accept_obj(int64_t o, int64_t v);
void jc_spliterator_sink_accept_int(int64_t o, int32_t v);
void jc_spliterator_sink_accept_long(int64_t o, int64_t v);
void jc_spliterator_sink_accept_double(int64_t o, int64_t v);
void jc_mmsink_accept_obj(int64_t o, int64_t v);
void jc_mmsink_accept_int(int64_t o, int32_t v);
void jc_mmsink_accept_long(int64_t o, int64_t v);
void jc_mmsink_accept_double(int64_t o, int64_t v);
int32_t jc_primiter_nextInt(int64_t o);
int64_t jc_primiter_nextLong(int64_t o);
int64_t jc_primiter_nextDouble(int64_t o);
int64_t jc_iter_next(int64_t o);

static void bind_builtins(void) {
  g_npe = jc_class_for_name("java/lang/NullPointerException");
  g_aioobe = jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException");
  g_arith = jc_class_for_name("java/lang/ArithmeticException");
  g_cce = jc_class_for_name("java/lang/ClassCastException");
  g_negarr = jc_class_for_name("java/lang/NegativeArraySizeException");
  g_sioobe = jc_class_for_name("java/lang/StringIndexOutOfBoundsException");
  g_ase = jc_class_for_name("java/lang/ArrayStoreException");
  g_soe = jc_class_for_name("java/lang/StackOverflowError");
  g_oom = jc_class_for_name("java/lang/OutOfMemoryError");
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
  g_object = jc_class_for_name("java/lang/Object");
  g_class_class = jc_class_for_name("java/lang/Class");
}

/* ---------------------------------------------------------------- frames */

static JC_THREAD_LOCAL jc_frame *g_frames;
static JC_THREAD_LOCAL int32_t tls_frames_registered;

/* Registry of each live thread's frame-head TLS address for thread dumps.
   Threads update only their own TLS head; the registry is touched once at
   thread start/exit. */
typedef struct jc_frame_reg {
  uintptr_t tid;
  jc_frame *volatile *head;
  struct jc_frame_reg *next;
} jc_frame_reg;
static pthread_mutex_t g_freg_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_key_t g_freg_key;
static pthread_once_t g_freg_once = PTHREAD_ONCE_INIT;
static jc_frame_reg *g_fregs;

static void jc_freg_destroy(void *p) {
  (void)p;
  uintptr_t tid = (uintptr_t)pthread_self();
  pthread_mutex_lock(&g_freg_mu);
  jc_frame_reg **pp = &g_fregs;
  while (*pp != NULL) {
    if ((*pp)->tid == tid) {
      jc_frame_reg *dead = *pp;
      *pp = dead->next;
      free(dead);
      break;
    }
    pp = &(*pp)->next;
  }
  pthread_mutex_unlock(&g_freg_mu);
  tls_frames_registered = 0;
}
static void jc_freg_key_init(void) { pthread_key_create(&g_freg_key, jc_freg_destroy); }
void jc_frames_register_current(void) {
  if (tls_frames_registered) return;
  pthread_once(&g_freg_once, jc_freg_key_init);
  uintptr_t tid = (uintptr_t)pthread_self();
  jc_frame_reg *r = (jc_frame_reg *)malloc(sizeof *r);
  if (r == NULL) return;
  r->tid = tid;
  r->head = &g_frames;
  pthread_mutex_lock(&g_freg_mu);
  r->next = g_fregs;
  g_fregs = r;
  pthread_mutex_unlock(&g_freg_mu);
  tls_frames_registered = 1;
  pthread_setspecific(g_freg_key, (void *)tid);
}
jc_frame *jc_frames_head_for(uintptr_t tid) {
  jc_frame *head = NULL;
  pthread_mutex_lock(&g_freg_mu);
  for (jc_frame_reg *r = g_fregs; r != NULL; r = r->next) {
    if (r->tid == tid) { head = *r->head; break; }
  }
  pthread_mutex_unlock(&g_freg_mu);
  return head;
}

static JC_THREAD_LOCAL int64_t g_pending;
static JC_THREAD_LOCAL int32_t g_throw_pc = -1;

static JC_THREAD_LOCAL int32_t g_traces;
static int32_t g_traces_global;

void jc_enable_traces(void) { g_traces = 1; g_traces_global = 1; }

static int32_t traces_enabled(void) { return g_traces || g_traces_global; }

#define JC_RAW_TRACE_MAGIC 0x4a435452u

typedef struct jc_raw_trace_frame {
  const char *cls;
  const char *method;
  const char *file;
  int32_t line;
  int32_t _pad;
} jc_raw_trace_frame;

typedef struct jc_raw_trace {
  uint32_t magic;
  int32_t count;
  jc_raw_trace_frame frames[1];
} jc_raw_trace;

static int frame_is_throwable_internal(const jc_frame *f, jc_class *exc);

static int64_t capture_raw_trace(int64_t obj) {
  jc_class *exc = obj ? ((jc_object *)(intptr_t)obj)->klass : NULL;
  int32_t count = 0;
  int32_t skipping = 1;
  for (jc_frame *f = g_frames; f != NULL; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    if (skipping && frame_is_throwable_internal(f, exc)) continue;
    skipping = 0;
    count++;
  }
  if (count <= 0) return 0;
  size_t bytes = sizeof(jc_raw_trace) +
                 (size_t)(count - 1) * sizeof(jc_raw_trace_frame);
  jc_raw_trace *t = (jc_raw_trace *)GC_MALLOC(bytes);
  if (t == NULL) return 0;
  t->magic = JC_RAW_TRACE_MAGIC;
  t->count = count;
  int32_t i = 0;
  skipping = 1;
  for (jc_frame *f = g_frames; f != NULL && i < count; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    if (skipping && frame_is_throwable_internal(f, exc)) continue;
    skipping = 0;
    t->frames[i].cls = f->cls;
    t->frames[i].method = f->method;
    t->frames[i].file = f->file;
    t->frames[i].line = f->line;
    i++;
  }
  return (int64_t)(intptr_t)t;
}

static int32_t is_raw_trace(int64_t p) {
  return p != 0 && ((jc_raw_trace *)(intptr_t)p)->magic == JC_RAW_TRACE_MAGIC;
}

static JC_THREAD_LOCAL jc_frame *g_frame_pool;
jc_frame *jc_frames_get_current(void) { return g_frames; }
void jc_frames_set_current(jc_frame *f) { g_frames = f; }

void *jc_frame_push(void) {
  if (!tls_frames_registered) jc_frames_register_current();
  jc_frame *f = g_frame_pool;
  if (f != NULL) g_frame_pool = f->prev;
  else f = (jc_frame *)malloc(sizeof(jc_frame));
  if (f == NULL) return NULL;
  f->prev = g_frames;
  f->pc = -1;
  f->line = 0;
  f->armed = 0;
  f->cls = NULL;
  f->method = NULL;
  f->file = NULL;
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

void jc_frame_source(const char *file) {
  if (g_frames == NULL) return;
  g_frames->file = file;
}

/* Return the first compiled caller frame outside java.util.logging. Used by
 * LogRecord source inference when Logger.log builds a record. */
int32_t jc_caller_frame(int64_t *cls_out, int64_t *method_out) {
  for (jc_frame *f = g_frames; f != NULL; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    if (strncmp(f->cls, "java/util/logging/", 18) == 0) continue;
    char buf[512];
    size_t n = 0;
    for (const char *c = f->cls; *c != 0 && n + 1 < sizeof buf; c++)
      buf[n++] = *c == '/' ? '.' : *c;
    buf[n] = '\0';
    if (cls_out) *cls_out = jc_string_from_utf8(buf, (int32_t)n);
    if (method_out) *method_out = jc_string_from_utf8(f->method, (int32_t)strlen(f->method));
    return 1;
  }
  return 0;
}

void jc_set_pc_line(int32_t pc, int32_t line) {
  if (g_frames) {
    g_frames->pc = pc;
    g_frames->line = line;
  }
}

/* StackTraceElement layout: +8 declaringClass, +16 methodName, +24 fileName,
   +32 lineNumber, +40 classLoaderName, +48 moduleName, +56 moduleVersion. */
static int64_t ste_new(const char *cls, const char *method, const char *source, int32_t line) {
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
  if (source != NULL && source[0] != 0) {
    for (const char *p = source; *p != 0 && fn < 250; p++) file[fn++] = *p;
  } else {
    const char *end = base + strlen(base);
    const char *dollar = strchr(base, '$');
    if (dollar != NULL && dollar > base) end = dollar;
    for (const char *p = base; p < end && fn < 200; p++) file[fn++] = *p;
    const char *suffix = ".java";
    for (int32_t i = 0; suffix[i] && fn < 250; i++) file[fn++] = suffix[i];
  }
  int64_t fname = (int64_t)(intptr_t)jc_string_from_utf8(file, fn);
  int64_t mname = (int64_t)(intptr_t)jc_string_from_utf8(method ? method : "?", (int32_t)strlen(method ? method : "?"));
  *(int64_t *)((char *)o + 8) = name;
  *(int64_t *)((char *)o + 16) = mname;
  *(int64_t *)((char *)o + 24) = fname;
  *(int32_t *)((char *)o + 32) = line;
  *(int64_t *)((char *)o + 40) = 0;
  *(int64_t *)((char *)o + 48) = 0;
  *(int64_t *)((char *)o + 56) = 0;
  return (int64_t)(intptr_t)o;
}

/* Stack traces are captured into the Throwable object when it is constructed
   or when fillInStackTrace() is called. Like HotSpot, leading frames belonging
   to the exception's own constructor chain (and fillInStackTrace override)
   are omitted. */
static int frame_is_throwable_internal(const jc_frame *f, jc_class *exc) {
  if (f->cls == NULL || f->method == NULL) return 0;
  if (strcmp(f->method, "<init>") != 0 && strcmp(f->method, "fillInStackTrace") != 0) return 0;
  jc_class *c = jc_class_for_name(f->cls);
  if (c == NULL || exc == NULL) return 0;
  for (jc_class *k = exc; k != NULL; k = k->super) {
    if (k == c) return 1;
  }
  return 0;
}

static int64_t build_trace_array(int64_t obj) {
  jc_class *exc = obj ? ((jc_object *)(intptr_t)obj)->klass : NULL;
  int32_t count = 0;
  int skipping = 1;
  for (jc_frame *f = g_frames; f != NULL; f = f->prev) {
    if (f->cls == NULL) continue;
    if (skipping && frame_is_throwable_internal(f, exc)) continue;
    skipping = 0;
    count++;
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t i = 0;
  skipping = 1;
  for (jc_frame *f = g_frames; f != NULL && i < count; f = f->prev) {
    if (f->cls == NULL) continue;
    if (skipping && frame_is_throwable_internal(f, exc)) continue;
    skipping = 0;
    int64_t e = ste_new(f->cls, f->method, f->file, f->line);
    *(int64_t *)(a->data + (size_t)i * 8) = e;
    i++;
  }
  return arr;
}

int64_t jc_frames_stack_trace_for(uintptr_t tid) {
  jc_frame *head = tid != 0 ? jc_frames_head_for(tid) : g_frames;
  int32_t count = 0;
  for (jc_frame *f = head; f; f = f->prev) if (f->cls && f->method) count++;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t i = 0;
  for (jc_frame *f = head; f; f = f->prev) {
    if (!f->cls || !f->method) continue;
    int64_t e = ste_new(f->cls, f->method, f->file, f->line);
    *(int64_t *)(a->data + (size_t)i * 8) = e;
    i++;
  }
  return arr;
}

int64_t jc_current_stack_trace(void) {
  int32_t count = 0;
  for (jc_frame *f = g_frames; f; f = f->prev) if (f->cls && f->method) count++;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr; int32_t i = 0;
  for (jc_frame *f = g_frames; f && i < count; f = f->prev) {
    if (!f->cls || !f->method) continue;
    *(int64_t *)(a->data + (size_t)i * 8) = ste_new(f->cls, f->method, f->file, f->line); i++;
  }
  return arr;
}

static void throwable_capture(int64_t obj) {
  if (obj == 0) return;
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  if (traces_enabled()) t->stack_trace = build_trace_array(obj);
  else t->stack_trace = capture_raw_trace(obj);
}

static void throwable_capture_ctor(int64_t obj) {
  if (obj == 0) return;
  jc_class *k = ((jc_object *)(intptr_t)obj)->klass;
  if (k != NULL && k->fill_in_stack_trace != NULL) {
    int64_t (*fn)(int64_t) = (int64_t (*)(int64_t))k->fill_in_stack_trace;
    fn(obj);
    return;
  }
  throwable_capture(obj);
}

static int64_t raw_trace_to_array(int64_t p) {
  jc_raw_trace *rt = (jc_raw_trace *)(intptr_t)p;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  jc_array *out = (jc_array *)jc_newarray(arrk, rt->count, 8);
  for (int32_t i = 0; i < rt->count; i++) {
    jc_raw_trace_frame *fr = &rt->frames[i];
    *(int64_t *)(out->data + (size_t)i * 8) =
        ste_new(fr->cls, fr->method, fr->file, fr->line);
  }
  return (int64_t)(intptr_t)out;
}

static int64_t copy_trace_array(int64_t arr) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/StackTraceElement;");
  if (arr == 0) return (int64_t)(intptr_t)jc_newarray(arrk, 0, 8);
  if (is_raw_trace(arr)) arr = raw_trace_to_array(arr);
  jc_array *src = (jc_array *)(intptr_t)arr;
  int32_t n = src->length;
  jc_array *out = (jc_array *)jc_newarray(arrk, n, 8);
  if (n > 0) memcpy(out->data, src->data, (size_t)n * 8);
  return (int64_t)(intptr_t)out;
}

int64_t jc_throwable_getStackTrace(int64_t o) {
  if (o == 0) {
    jc_throw_null();
    return 0;
  }
  jc_throwable *t = (jc_throwable *)(intptr_t)o;
  if (is_raw_trace(t->stack_trace))
    t->stack_trace = raw_trace_to_array(t->stack_trace);
  return copy_trace_array(t->stack_trace);
}

void jc_ste_init7(int64_t o, int64_t classLoader, int64_t module, int64_t version,
                  int64_t cls, int64_t method, int64_t file, int32_t line) {
  if (cls == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "Declaring class is null");
    return;
  }
  if (method == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "Method name is null");
    return;
  }
  *(int64_t *)((char *)(intptr_t)o + 8) = cls;
  *(int64_t *)((char *)(intptr_t)o + 16) = method;
  *(int64_t *)((char *)(intptr_t)o + 24) = file;
  *(int32_t *)((char *)(intptr_t)o + 32) = line;
  *(int64_t *)((char *)(intptr_t)o + 40) = classLoader;
  *(int64_t *)((char *)(intptr_t)o + 48) = module;
  *(int64_t *)((char *)(intptr_t)o + 56) = version;
}

void jc_ste_init(int64_t o, int64_t cls, int64_t method, int64_t file, int32_t line) {
  jc_ste_init7(o, 0, 0, 0, cls, method, file, line);
}

int64_t jc_ste_class(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_ste_method(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_ste_file(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 24); }
int32_t jc_ste_line(int64_t o) { return *(int32_t *)((char *)(intptr_t)o + 32); }
int64_t jc_ste_classLoaderName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 40); }
int64_t jc_ste_moduleName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 48); }
int64_t jc_ste_moduleVersion(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 56); }
int32_t jc_ste_isNativeMethod(int64_t o) { return jc_ste_line(o) == -2; }

static int32_t ste_str_nonempty(int64_t s) {
  return s != 0 && ((jc_string *)(intptr_t)s)->length > 0;
}

int64_t jc_ste_toString(int64_t o) {
  int64_t sb = jc_sb_new();
  int64_t loader = jc_ste_classLoaderName(o);
  if (ste_str_nonempty(loader)) {
    jc_sb_append_str(sb, loader);
    jc_sb_append_char(sb, '/');
  }
  int64_t module = jc_ste_moduleName(o);
  if (ste_str_nonempty(module)) {
    jc_sb_append_str(sb, module);
    int64_t version = jc_ste_moduleVersion(o);
    if (ste_str_nonempty(version)) {
      jc_sb_append_char(sb, '@');
      jc_sb_append_str(sb, version);
    }
  }
  if (jc_sb_length(sb) > 0) jc_sb_append_char(sb, '/');
  jc_sb_append_str(sb, jc_ste_class(o));
  jc_sb_append_char(sb, '.');
  jc_sb_append_str(sb, jc_ste_method(o));
  jc_sb_append_char(sb, '(');
  int32_t line = jc_ste_line(o);
  if (line == -2) {
    jc_sb_append_str(sb, jc_string_from_utf8("Native Method", 13));
  } else if (jc_ste_file(o) == 0) {
    jc_sb_append_str(sb, jc_string_from_utf8("Unknown Source", 14));
  } else {
    jc_sb_append_str(sb, jc_ste_file(o));
    if (line >= 0) {
      jc_sb_append_char(sb, ':');
      jc_sb_append_int(sb, line);
    }
  }
  jc_sb_append_char(sb, ')');
  return jc_sb_to_string(sb);
}

int32_t jc_ste_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *bk = jc_class_of(b);
  if (bk == NULL || bk->name == NULL || strcmp(bk->name, "java/lang/StackTraceElement") != 0) return 0;
  return jc_ste_line(a) == jc_ste_line(b) &&
         jc_str_equals(jc_ste_class(a), jc_ste_class(b)) &&
         jc_str_equals(jc_ste_classLoaderName(a), jc_ste_classLoaderName(b)) &&
         jc_str_equals(jc_ste_moduleName(a), jc_ste_moduleName(b)) &&
         jc_str_equals(jc_ste_moduleVersion(a), jc_ste_moduleVersion(b)) &&
         jc_str_equals(jc_ste_method(a), jc_ste_method(b)) &&
         jc_str_equals(jc_ste_file(a), jc_ste_file(b));
}

static int32_t ste_str_hash(int64_t s) { return s == 0 ? 0 : jc_str_hashCode(s); }

int32_t jc_ste_hashCode(int64_t o) {
  uint32_t h = 31u * (uint32_t)jc_str_hashCode(jc_ste_class(o)) + (uint32_t)jc_str_hashCode(jc_ste_method(o));
  h = 31u * h + (uint32_t)ste_str_hash(jc_ste_classLoaderName(o));
  h = 31u * h + (uint32_t)ste_str_hash(jc_ste_moduleName(o));
  h = 31u * h + (uint32_t)ste_str_hash(jc_ste_moduleVersion(o));
  h = 31u * h + (uint32_t)ste_str_hash(jc_ste_file(o));
  h = 31u * h + (uint32_t)jc_ste_line(o);
  return (int32_t)h;
}

void jc_frame_pop(void) {
  jc_frame *f = g_frames;
  if (f == NULL) return;
  g_frames = f->prev;
  f->prev = g_frame_pool;
  g_frame_pool = f;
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
static JC_THREAD_LOCAL jc_tlab *tls_tlab;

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

static uint32_t g_alloc_pressure_tick;
static void *jc_gc_alloc(size_t bytes) {
  if (bytes == 0) bytes = 1;
  if (bytes >= 65536u ||
      ((__atomic_add_fetch(&g_alloc_pressure_tick, 1, __ATOMIC_RELAXED) & 1023u) == 0)) {
    jc_ref_soft_pressure_check();
  }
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
  jc_stack_init_current();
  jc_heap_configure();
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
  if (!setlocale(LC_CTYPE, "C.UTF-8") && !setlocale(LC_CTYPE, "C.utf8")) {
    setlocale(LC_CTYPE, "");
  }
  jc_console_init();
  jc_net_init();
  jc_safepoint_init();
#ifndef JC_NO_GC
  /* Generated code may create threads that allocate through the collector. */
  GC_allow_register_threads();
  jc_heap_after_gc_init();
  if (pthread_key_create(&g_tlab_key, jc_tlab_thread_exit) == 0) {
    g_tlab_key_ready = 1;
  }
#endif
  bind_builtins();
  jc_ref_init();
  jc_gc_log_init();
  jc_platform_signals_init();
  jc_crash_init();
  jc_frames_register_current();
  jc_thread_current();
  atexit(jc_runtime_cleanup_on_exit);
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
static JC_THREAD_LOCAL int32_t tls_in_shutdown_hook;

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
    jc_runtime_cleanup_on_exit();
    pthread_mutex_lock(&g_shutdown_lock);
    g_shutdown_state = 2;
    jc_cond_broadcast(&g_shutdown_cv);
    pthread_mutex_unlock(&g_shutdown_lock);
  } else if (g_shutdown_state == 1) {
    if (!tls_in_shutdown_hook) {
      while (g_shutdown_state != 2) jc_cond_wait(&g_shutdown_cv, &g_shutdown_lock);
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

void jc_runtime_cleanup_on_exit(void) {
  static pthread_mutex_t cleanup_mu = PTHREAD_MUTEX_INITIALIZER;
  static int32_t cleanup_done;
  pthread_mutex_lock(&cleanup_mu);
  int32_t run = cleanup_done == 0;
  cleanup_done = 1;
  pthread_mutex_unlock(&cleanup_mu);
  if (!run) return;
  jc_attach_cleanup();
  jc_file_cleanup_on_exit();
  jc_jni_cleanup_temps();
}

void jc_runtime_halt(int64_t runtime, int32_t code) {
  (void)runtime;
  fflush(stdout);
  fflush(stderr);
#ifdef _WIN32
  _exit(code);
#else
  _exit(code);
#endif
}

void jc_exit(int32_t code) {
  jc_security_check_exit_status(code);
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

int64_t jc_runtime_freeMemory(int64_t runtime) {
  (void)runtime;
  return jc_heap_free_bytes();
}

int64_t jc_runtime_totalMemory(int64_t runtime) {
  (void)runtime;
  return jc_heap_total_bytes();
}

int64_t jc_runtime_maxMemory(int64_t runtime) {
  (void)runtime;
  return jc_heap_max_bytes();
}

void jc_runtime_gc(int64_t runtime) {
  (void)runtime;
  jc_system_gc();
}

void jc_runtime_runFinalization(int64_t runtime) {
  (void)runtime;
  jc_system_runFinalization();
}

int32_t jc_runtime_availableProcessors(int64_t runtime) {
  (void)runtime;
#ifdef _WIN32
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  return si.dwNumberOfProcessors > 0 ? (int32_t)si.dwNumberOfProcessors : 1;
#else
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  return n > 0 ? (int32_t)n : 1;
#endif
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

/* Guard against recursive OutOfMemoryError construction if the heap is
 * completely exhausted while allocating the exception object itself. */
static JC_THREAD_LOCAL int32_t tls_throwing_oom;

static void throw_oom(const char *msg) {
  jc_class *k = g_oom != NULL ? g_oom : jc_class_for_name("java/lang/OutOfMemoryError");
  if (tls_throwing_oom) {
    fflush(stdout);
    fprintf(stderr, "jc: %s\n", msg ? msg : "java.lang.OutOfMemoryError");
    abort();
  }
  tls_throwing_oom = 1;
  jc_vm_on_oom(msg);
  jc_throw_class(k, msg);
  tls_throwing_oom = 0;
}

void *jc_alloc(jc_class *k) {
  jc_object *o = (jc_object *)jc_gc_alloc((size_t)k->size);
  if (o == NULL) {
    throw_oom("Java heap space");
    return NULL;
  }
  o->klass = k;
  if (k->finalizer != NULL) jc_finalizer_register(o, k->finalizer);
  return o;
}

void *jc_newarray(jc_class *k, int32_t len, int32_t elem_size) {
  if (len < 0) jc_throw_negarr(len);
  if (len > 2147483639) throw_oom("Requested array size exceeds VM limit");
  size_t bytes = sizeof(jc_array) + (size_t)len * (size_t)elem_size;
  bytes = (bytes + 7u) & ~(size_t)7u;
  int64_t maxHeap = jc_heap_max_bytes();
  if (maxHeap > 0 && bytes > (size_t)maxHeap) {
    throw_oom("Java heap space");
    return NULL;
  }
  jc_array *a = (jc_array *)jc_gc_alloc(bytes);
  if (a == NULL) {
    throw_oom("Java heap space");
    return NULL;
  }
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
    jc_throw_index(idx, arr->length);
  }
}

void jc_throw_index(int32_t idx, int32_t len) {
  char buf[96];
  snprintf(buf, sizeof buf, "Index %d out of bounds for length %d", idx, len);
  jc_throw_class(g_aioobe, buf);
}

void jc_throw_sioobe_index(int32_t idx, int32_t len) {
  char buf[96];
  snprintf(buf, sizeof buf, "Index %d out of bounds for length %d", idx, len);
  jc_throw_class(g_sioobe, buf);
}

void jc_throw_sioobe_range(int32_t begin, int32_t end, int32_t len) {
  char buf[128];
  snprintf(buf, sizeof buf, "Range [%d, %d) out of bounds for length %d", begin, end, len);
  jc_throw_class(g_sioobe, buf);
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
  if (kind == JC_EL_REF) jc_check_array_store((int64_t)(intptr_t)a, v);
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

void jc_check_array_store(int64_t arr, int64_t val) {
  if (arr == 0 || val == 0) return;
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_class *comp = a->klass != NULL ? a->klass->component : NULL;
  if (comp == NULL || jc_instanceof(val, comp)) return;
  jc_class *vk = jc_class_of(val);
  char name[512];
  class_display_name(vk != NULL ? vk->name : "?", name, sizeof name);
  jc_throw_class(g_ase != NULL ? g_ase : jc_class_for_name("java/lang/ArrayStoreException"), name);
}

/* ---------------------------------------------------------------- classes */

jc_class *jc_class_of(int64_t obj) {
  if (obj == 0) return NULL;
  return ((jc_object *)(intptr_t)obj)->klass;
}

static int iface_is_depth(jc_class *k, jc_class *iface, int depth) {
  if (k == NULL || iface == NULL || depth > 64) return 0;
  if (k == iface) return 1;
  for (int32_t i = 0; i < k->iface_count; i++) {
    jc_class *im = k->ifaces[i].iface;
    if (im == NULL) continue;
    if (iface_is_depth(im, iface, depth + 1)) return 1;
  }
  return 0;
}

static int iface_is(jc_class *k, jc_class *iface) {
  return iface_is_depth(k, iface, 0);
}

/* builtin_implements covers native containers/strings whose class metadata has
 * no interface maps but which do implement the JDK interfaces. */
static int builtin_implements(jc_class *k, jc_class *iface) {
  const char *c = k->name;
  const char *i = iface->name;
  if (strncmp(c, "jdk/random/", 11) == 0) {
    int lxm = strstr(c, "MixRandom") != NULL;
    int jump = strstr(c, "Xoroshiro") != NULL || strstr(c, "Xoshiro") != NULL;
    if (strcmp(i, "java/util/random/RandomGenerator") == 0 ||
        strcmp(i, "java/util/random/RandomGenerator$StreamableGenerator") == 0) return 1;
    if (strcmp(i, "java/util/random/RandomGenerator$SplittableGenerator") == 0) return lxm;
    if (strcmp(i, "java/util/random/RandomGenerator$JumpableGenerator") == 0 ||
        strcmp(i, "java/util/random/RandomGenerator$LeapableGenerator") == 0) return jump;
    if (strcmp(i, "java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator") == 0) return 0;
  }
  if (strcmp(c, "jc/RandomIntSupplier") == 0 && strcmp(i, "java/util/function/IntSupplier") == 0) return 1;
  if (strcmp(c, "jc/RandomLongSupplier") == 0 && strcmp(i, "java/util/function/LongSupplier") == 0) return 1;
  if (strcmp(c, "jc/RandomDoubleSupplier") == 0 && strcmp(i, "java/util/function/DoubleSupplier") == 0) return 1;
  if (strcmp(c, "jc/AttributedIterator") == 0) {
    return strcmp(i, "java/text/AttributedCharacterIterator") == 0 ||
           strcmp(i, "java/text/CharacterIterator") == 0 ||
           strcmp(i, "java/lang/Cloneable") == 0;
  }
  int iter = strcmp(i, "java/lang/Iterable") == 0;
  int coll = strcmp(i, "java/util/Collection") == 0 || iter;
  int list = strcmp(i, "java/util/List") == 0;
  int queue = strcmp(i, "java/util/Queue") == 0;
  int deque = strcmp(i, "java/util/Deque") == 0;
  int map = strcmp(i, "java/util/Map") == 0;
  int set = strcmp(i, "java/util/Set") == 0;
  int cmpable = strcmp(i, "java/lang/Comparable") == 0;
  int seq = strcmp(i, "java/lang/CharSequence") == 0;
  if (strcmp(c, "jc/RsaPublicKey") == 0) {
    return strcmp(i, "java/security/interfaces/RSAPublicKey") == 0 ||
           strcmp(i, "java/security/interfaces/RSAKey") == 0 ||
           strcmp(i, "java/security/PublicKey") == 0 ||
           strcmp(i, "java/security/Key") == 0 ||
           strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "jc/RsaPrivateKey") == 0) {
    return strcmp(i, "java/security/interfaces/RSAPrivateCrtKey") == 0 ||
           strcmp(i, "java/security/interfaces/RSAPrivateKey") == 0 ||
           strcmp(i, "java/security/interfaces/RSAKey") == 0 ||
           strcmp(i, "java/security/PrivateKey") == 0 ||
           strcmp(i, "java/security/Key") == 0 ||
           strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "jc/EcPublicKey") == 0) {
    return strcmp(i, "java/security/interfaces/ECPublicKey") == 0 ||
           strcmp(i, "java/security/interfaces/ECKey") == 0 ||
           strcmp(i, "java/security/PublicKey") == 0 ||
           strcmp(i, "java/security/Key") == 0 ||
           strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "jc/EcPrivateKey") == 0) {
    return strcmp(i, "java/security/interfaces/ECPrivateKey") == 0 ||
           strcmp(i, "java/security/interfaces/ECKey") == 0 ||
           strcmp(i, "java/security/PrivateKey") == 0 ||
           strcmp(i, "java/security/Key") == 0 ||
           strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "javax/crypto/spec/SecretKeySpec") == 0) {
    return strcmp(i, "javax/crypto/SecretKey") == 0 ||
           strcmp(i, "java/security/Key") == 0 ||
           strcmp(i, "java/security/spec/KeySpec") == 0 ||
           strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "javax/crypto/spec/IvParameterSpec") == 0 ||
      strcmp(c, "javax/crypto/spec/GCMParameterSpec") == 0 ||
      strcmp(c, "java/security/spec/ECGenParameterSpec") == 0 ||
      strcmp(c, "java/security/spec/PSSParameterSpec") == 0) {
    return strcmp(i, "java/security/spec/AlgorithmParameterSpec") == 0;
  }
  if (strcmp(c, "java/security/spec/X509EncodedKeySpec") == 0 ||
      strcmp(c, "java/security/spec/PKCS8EncodedKeySpec") == 0 ||
      strcmp(c, "java/security/spec/EncodedKeySpec") == 0) {
    return strcmp(i, "java/security/spec/KeySpec") == 0 ||
           strcmp(i, "java/security/spec/EncodedKeySpec") == 0;
  }
  if (strcmp(c, "java/security/cert/X509Certificate") == 0) {
    return strcmp(i, "java/security/cert/X509Extension") == 0;
  }
  if (strcmp(c, "javax/security/auth/x500/X500Principal") == 0) {
    return strcmp(i, "java/security/Principal") == 0 || strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "java/security/KeyStore$PasswordProtection") == 0) {
    return strcmp(i, "java/security/KeyStore$ProtectionParameter") == 0 || strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "java/security/SecureRandom") == 0) {
    return strcmp(i, "java/io/Serializable") == 0;
  }
  for (jc_class *cur = k; cur != NULL; cur = cur->super) {
    if (cur->name != NULL && strcmp(cur->name, "java/sql/SQLException") == 0 &&
        strcmp(i, "java/lang/Iterable") == 0) return 1;
  }
  if (strcmp(c, "java/sql/JDBCType") == 0 && strcmp(i, "java/sql/SQLType") == 0) return 1;
  if (strncmp(c, "java/util/Collections$", 22) == 0) {
    const char *w = c + 22;
    if (strncmp(w, "Unmodifiable", 12) != 0 && strncmp(w, "Synchronized", 12) != 0) return 0;
    if (strstr(w, "Map") != NULL) {
      if (strstr(w, "SortedMap") != NULL && strcmp(i, "java/util/SortedMap") == 0) return 1;
      if (strstr(w, "NavigableMap") != NULL &&
          (strcmp(i, "java/util/NavigableMap") == 0 || strcmp(i, "java/util/SortedMap") == 0)) return 1;
      return map;
    }
    if (strstr(w, "List") != NULL) return coll || list;
    if (strstr(w, "Set") != NULL) {
      if (strstr(w, "SortedSet") != NULL && strcmp(i, "java/util/SortedSet") == 0) return 1;
      if (strstr(w, "NavigableSet") != NULL &&
          (strcmp(i, "java/util/NavigableSet") == 0 || strcmp(i, "java/util/SortedSet") == 0)) return 1;
      return set || coll || iter;
    }
    if (strstr(w, "Collection") != NULL) return coll;
    return 0;
  }
  if (strcmp(c, "java/util/ArrayList") == 0) return coll || list;
  if (strcmp(c, "java/util/Stack") == 0) return coll || list || iter;
  if (strcmp(c, "java/io/DataInputStream") == 0 && strcmp(i, "java/io/DataInput") == 0) return 1;
  if (strcmp(c, "java/io/DataOutputStream") == 0 && strcmp(i, "java/io/DataOutput") == 0) return 1;
  if (strcmp(c, "java/util/LinkedList") == 0) return coll || list || queue || deque;
  if (strcmp(c, "java/util/ArrayDeque") == 0) return coll || queue || deque;
  if (strcmp(c, "java/util/PriorityQueue") == 0) return coll || queue;
  if (strcmp(c, "java/util/HashMap") == 0 || strcmp(c, "java/util/LinkedHashMap") == 0 ||
      strcmp(c, "java/util/IdentityHashMap") == 0 || strcmp(c, "java/util/WeakHashMap") == 0 ||
      strcmp(c, "java/util/EnumMap") == 0) {
    return map;
  }
  if (strcmp(c, "java/util/EnumSet") == 0) return set || coll || iter;
  if (strcmp(c, "java/util/BitSet") == 0) return strcmp(i, "java/lang/Cloneable") == 0;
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
  if (strcmp(c, "jc/CookieStoreImpl") == 0 && strcmp(i, "java/net/CookieStore") == 0) return 1;
  if (strcmp(c, "jc/CookiePolicyImpl") == 0 && strcmp(i, "java/net/CookiePolicy") == 0) return 1;
  if (strcmp(c, "jc/PkixTrustManager") == 0) {
    return strcmp(i, "javax/net/ssl/X509TrustManager") == 0 ||
           strcmp(i, "javax/net/ssl/TrustManager") == 0;
  }
  if (strcmp(c, "java/lang/String") == 0) return seq || cmpable;
  if (strcmp(c, "java/nio/CharBuffer") == 0) {
    return seq || cmpable || strcmp(i, "java/lang/Appendable") == 0;
  }
  if (strcmp(c, "java/nio/charset/Charset") == 0) return cmpable;
  if (strcmp(c, "java/text/Collator") == 0 || strcmp(c, "java/text/RuleBasedCollator") == 0) {
    return strcmp(i, "java/util/Comparator") == 0;
  }
  if (strcmp(c, "java/lang/String$CaseInsensitiveComparator") == 0) {
    return strcmp(i, "java/util/Comparator") == 0;
  }
  if (strcmp(c, "java/lang/StringBuilder") == 0 || strcmp(c, "java/lang/StringBuffer") == 0) {
    return seq || cmpable || strcmp(i, "java/lang/Appendable") == 0;
  }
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
      strcmp(c, "java/time/DayOfWeek") == 0 || strcmp(c, "java/time/YearMonth") == 0 ||
      strcmp(c, "java/time/MonthDay") == 0) {
    return cmpable;
  }
  int isAT = strcmp(i, "java/lang/reflect/AnnotatedType") == 0;
  int isAE = strcmp(i, "java/lang/reflect/AnnotatedElement") == 0;
  if (strcmp(c, "java/lang/reflect/Parameter") == 0 ||
      strcmp(c, "java/lang/reflect/RecordComponent") == 0) {
    return isAE;
  }
  if (strcmp(c, "jc/AnnotatedArrayTypeImpl") == 0) {
    return strcmp(i, "java/lang/reflect/AnnotatedArrayType") == 0 || isAT || isAE;
  }
  if (strcmp(c, "jc/AnnotatedParameterizedTypeImpl") == 0) {
    return strcmp(i, "java/lang/reflect/AnnotatedParameterizedType") == 0 || isAT || isAE;
  }
  if (strcmp(c, "jc/AnnotatedTypeVariableImpl") == 0) {
    return strcmp(i, "java/lang/reflect/AnnotatedTypeVariable") == 0 || isAT || isAE;
  }
  if (strcmp(c, "jc/AnnotatedWildcardTypeImpl") == 0) {
    return strcmp(i, "java/lang/reflect/AnnotatedWildcardType") == 0 || isAT || isAE;
  }
  if (strcmp(c, "jc/AnnotatedTypeImpl") == 0) return isAT || isAE;
  int isType = strcmp(i, "java/lang/reflect/Type") == 0;
  if (strcmp(c, "jc/ParameterizedTypeImpl") == 0) {
    return strcmp(i, "java/lang/reflect/ParameterizedType") == 0 || isType;
  }
  if (strcmp(c, "jc/GenericArrayTypeImpl") == 0) {
    return strcmp(i, "java/lang/reflect/GenericArrayType") == 0 || isType;
  }
  if (strcmp(c, "jc/WildcardTypeImpl") == 0) {
    return strcmp(i, "java/lang/reflect/WildcardType") == 0 || isType;
  }
  if (strcmp(c, "jc/TypeVariableImpl") == 0) {
    return strcmp(i, "java/lang/reflect/TypeVariable") == 0 || isType;
  }
  if (strcmp(c, "java/lang/Class") == 0) {
    return isType || isAE || strcmp(i, "java/lang/reflect/GenericDeclaration") == 0 ||
           strcmp(i, "java/lang/reflect/Type") == 0 ||
           strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "java/lang/reflect/Method") == 0 ||
      strcmp(c, "java/lang/reflect/Constructor") == 0) {
    return isAE || strcmp(i, "java/lang/reflect/GenericDeclaration") == 0 ||
           strcmp(i, "java/lang/reflect/Executable") == 0 ||
           strcmp(i, "java/lang/reflect/Member") == 0 ||
           strcmp(i, "java/lang/reflect/AnnotatedElement") == 0;
  }
  if (strcmp(c, "java/lang/reflect/Field") == 0) {
    return isAE || strcmp(i, "java/lang/reflect/Member") == 0 ||
           strcmp(i, "java/lang/reflect/AnnotatedElement") == 0;
  }
  if (strcmp(c, "javax/security/auth/x500/X500Principal") == 0) {
    return strcmp(i, "java/security/Principal") == 0 || strcmp(i, "java/io/Serializable") == 0;
  }
  if (strcmp(c, "java/net/StdSocketOption") == 0) {
    return strcmp(i, "java/net/SocketOption") == 0;
  }
  if (strcmp(c, "java/net/StandardProtocolFamily") == 0) {
    return strcmp(i, "java/net/ProtocolFamily") == 0;
  }
  if (strcmp(c, "java/nio/channels/SocketChannel") == 0) {
    return strcmp(i, "java/nio/channels/Channel") == 0 ||
           strcmp(i, "java/nio/channels/NetworkChannel") == 0 ||
           strcmp(i, "java/nio/channels/ReadableByteChannel") == 0 ||
           strcmp(i, "java/nio/channels/WritableByteChannel") == 0 ||
           strcmp(i, "java/nio/channels/ByteChannel") == 0 ||
           strcmp(i, "java/io/Closeable") == 0 ||
           strcmp(i, "java/lang/AutoCloseable") == 0;
  }
  if (strcmp(c, "java/nio/channels/ServerSocketChannel") == 0) {
    return strcmp(i, "java/nio/channels/Channel") == 0 ||
           strcmp(i, "java/nio/channels/NetworkChannel") == 0 ||
           strcmp(i, "java/io/Closeable") == 0 ||
           strcmp(i, "java/lang/AutoCloseable") == 0;
  }
  if (strcmp(c, "java/util/logging/Logging") == 0)
    return strcmp(i, "java/util/logging/LoggingMXBean") == 0;
  if (strcmp(c, "java/util/logging/Logger") == 0 ||
      strcmp(c, "java/util/logging/Level") == 0 ||
      strcmp(c, "java/util/logging/LogRecord") == 0 ||
      strcmp(c, "java/util/logging/LoggingPermission") == 0) {
    return strcmp(i, "java/io/Serializable") == 0;
  }
  if (!strcmp(c, "jc/MBeanServerImpl")) return !strcmp(i, "javax/management/MBeanServer") || !strcmp(i, "javax/management/MBeanServerConnection");
  if (!strcmp(c, "jc/JmxListener")) return !strcmp(i, "javax/management/NotificationListener");
  if (!strcmp(c, "jc/JmxRmiServer")) return !strcmp(i, "javax/management/remote/rmi/RMIServer") || !strcmp(i, "java/rmi/Remote");
  if (!strcmp(c, "jc/JmxRmiConnection")) return !strcmp(i, "javax/management/remote/rmi/RMIConnection") || !strcmp(i, "java/rmi/Remote") || !strcmp(i, "java/io/Closeable") || !strcmp(i, "java/lang/AutoCloseable");
  if (!strcmp(c, "jc/JmxRemoteConnection")) return !strcmp(i, "javax/management/MBeanServerConnection");
  if (!strcmp(c, "jc/JmxRemoteListenerImpl")) return !strcmp(i, "jc/JmxRemoteCallback") || !strcmp(i, "java/rmi/Remote");
  if (!strcmp(c, "jc/JmxRemoteNotifyListener")) return !strcmp(i, "javax/management/NotificationListener");
  if (!strcmp(c, "jc/JmxRemoteCallback")) return !strcmp(i, "java/rmi/Remote");
  if (!strcmp(c, "javax/management/remote/rmi/RMIServer")) return !strcmp(i, "java/rmi/Remote");
  if (!strcmp(c, "javax/management/remote/rmi/RMIConnection")) return !strcmp(i, "java/rmi/Remote") || !strcmp(i, "java/io/Closeable") || !strcmp(i, "java/lang/AutoCloseable");
  if (!strcmp(c, "javax/management/ObjectName")) return cmpable || !strcmp(i, "javax/management/QueryExp") || !strcmp(i, "java/io/Serializable");
  if (!strcmp(c, "javax/management/openmbean/CompositeDataSupport")) return !strcmp(i, "javax/management/openmbean/CompositeData") || !strcmp(i, "java/io/Serializable");
  if (!strcmp(c, "com/sun/management/GcInfo")) return !strcmp(i, "javax/management/openmbean/CompositeData") || !strcmp(i, "javax/management/openmbean/CompositeDataView");
  if (!strcmp(c, "javax/management/AttributeList")) return list || coll || iter || !strcmp(i, "java/io/Serializable");
  if (!strcmp(c, "java/util/Hashtable") || !strcmp(c, "java/util/Properties")) return map || !strcmp(i, "java/io/Serializable") || !strcmp(i, "java/lang/Cloneable");
  if (!strcmp(c, "javax/management/StandardMBean")) return !strcmp(i, "javax/management/DynamicMBean") || !strcmp(i, "javax/management/MBeanRegistration");
  if (!strcmp(c, "javax/management/NotificationBroadcasterSupport") || !strcmp(c, "javax/management/remote/JMXConnectorServer") || !strcmp(c, "javax/management/remote/rmi/RMIConnectorServer")) {
    if (!strcmp(i, "javax/management/NotificationEmitter") || !strcmp(i, "javax/management/NotificationBroadcaster")) return 1;
    if (!strcmp(i, "javax/management/remote/JMXConnectorServerMBean") || !strcmp(i, "javax/management/MBeanRegistration") || !strcmp(i, "javax/management/remote/JMXAddressable")) return 1;
  }
  if (!strcmp(c, "javax/management/remote/rmi/RMIConnector")) return !strcmp(i, "javax/management/remote/JMXConnector") || !strcmp(i, "javax/management/remote/JMXAddressable") || !strcmp(i, "java/io/Closeable") || !strcmp(i, "java/lang/AutoCloseable") || !strcmp(i, "java/io/Serializable");
  if (!strcmp(c, "javax/management/NotificationFilterSupport")) return !strcmp(i, "javax/management/NotificationFilter") || !strcmp(i, "java/io/Serializable");
  if (!strncmp(c, "java/lang/management/", 21) || !strncmp(c, "com/sun/management/", 19)) {
    if (strstr(c, "MXBean") && !strcmp(i, "java/lang/management/PlatformManagedObject")) return 1;
    if (!strcmp(c, "java/lang/management/GarbageCollectorMXBean") && (!strcmp(i, "java/lang/management/MemoryManagerMXBean") || !strcmp(i, "com/sun/management/GarbageCollectorMXBean"))) return 1;
    if (!strcmp(c, "com/sun/management/GarbageCollectorMXBean") && !strcmp(i, "java/lang/management/MemoryManagerMXBean")) return 1;
    if (!strcmp(c, "java/lang/management/OperatingSystemMXBean") && !strcmp(i, "com/sun/management/OperatingSystemMXBean")) return 1;
    if (!strcmp(c, "java/lang/management/ThreadMXBean") && !strcmp(i, "com/sun/management/ThreadMXBean")) return 1;
    if (!strcmp(c, "java/lang/management/MemoryMXBean") || !strcmp(c, "java/lang/management/GarbageCollectorMXBean") ||
        !strcmp(c, "com/sun/management/GarbageCollectorMXBean")) {
      if (!strcmp(i, "javax/management/NotificationEmitter") || !strcmp(i, "javax/management/NotificationBroadcaster")) return 1;
    }
  }
  return 0;
}

static int class_is_bootstrap(const char *name) {
  if (name == NULL) return 0;
  if (name[0] == '[') {
    while (*name == '[') name++;
    if (*name == 'L') {
      char buf[512];
      size_t n = strlen(name);
      if (n < 2 || n >= sizeof buf) return 0;
      memcpy(buf, name + 1, n - 2);
      buf[n - 2] = 0;
      return class_is_bootstrap(buf);
    }
    return 1;
  }
  return strncmp(name, "java/", 5) == 0 || strncmp(name, "javax/", 6) == 0 ||
         strncmp(name, "jdk/", 4) == 0 || strncmp(name, "sun/", 4) == 0;
}

static void class_display_name(const char *name, char *out, size_t cap) {
  size_t i = 0;
  if (name == NULL) name = "?";
  for (; name[i] != 0 && i + 1 < cap; i++) out[i] = name[i] == '/' ? '.' : name[i];
  out[i] = 0;
}

static const char *class_module_desc(const char *name) {
  return class_is_bootstrap(name) ? "module java.base of loader 'bootstrap'"
                                  : "unnamed module of loader 'app'";
}

static void throw_classcast_from(int64_t obj, jc_class *k) {
  jc_class *fromk = jc_class_of(obj);
  const char *from = fromk != NULL ? fromk->name : "?";
  const char *to = k != NULL ? k->name : "?";
  char fbuf[512], tbuf[512], msg[1536];
  class_display_name(from, fbuf, sizeof fbuf);
  class_display_name(to, tbuf, sizeof tbuf);
  const char *fm = class_module_desc(from);
  const char *tm = class_module_desc(to);
  if (strcmp(fm, tm) == 0) {
    snprintf(msg, sizeof msg,
             "class %s cannot be cast to class %s (%s and %s are in %s)",
             fbuf, tbuf, fbuf, tbuf, fm);
  } else {
    snprintf(msg, sizeof msg,
             "class %s cannot be cast to class %s (%s is in %s; %s is in %s)",
             fbuf, tbuf, fbuf, fm, tbuf, tm);
  }
  jc_throw_class(g_cce != NULL ? g_cce : jc_class_for_name("java/lang/ClassCastException"), msg);
}

static int32_t class_is_assignable(jc_class *sup, jc_class *sub) {
  if (!sup || !sub) return 0;
  if (sup == sub) return 1;
  if (sup == g_object || (g_object == NULL && strcmp(sup->name, "java/lang/Object") == 0)) return 1;
  if (sup->kind == JC_KIND_ARRAY) {
    if (sub->kind != JC_KIND_ARRAY) return 0;
    jc_class *sc = sup->component;
    jc_class *tc = sub->component;
    if (!sc || !tc) return 0;
    if (jc_class_isPrimitive((int64_t)(intptr_t)sc))
      return sc == tc || strcmp(sc->name, tc->name) == 0;
    if (jc_class_isPrimitive((int64_t)(intptr_t)tc)) return 0;
    return class_is_assignable(sc, tc);
  }
  if (sub->kind == JC_KIND_ARRAY) {
    return strcmp(sup->name, "java/lang/Cloneable") == 0 ||
           strcmp(sup->name, "java/io/Serializable") == 0;
  }
  for (jc_class *c = sub; c; c = c->super) {
    if (c == sup || strcmp(c->name, sup->name) == 0) return 1;
    if (iface_is(c, sup)) return 1;
    for (int32_t i = 0; i < c->iface_count; i++) {
      jc_class *im = c->ifaces[i].iface;
      if (im != NULL && strcmp(im->name, sup->name) == 0) return 1;
    }
  }
  return builtin_implements(sub, sup);
}

int64_t jc_checkcast(int64_t obj, jc_class *k) {
  if (obj != 0 && !jc_instanceof(obj, k)) throw_classcast_from(obj, k);
  return obj;
}

int32_t jc_instanceof(int64_t obj, jc_class *k) {
  if (obj == 0 || k == NULL) return 0;
  if (k == g_object || (g_object == NULL && strcmp(k->name, "java/lang/Object") == 0)) return 1;
  if (jc_is_class_object(obj)) {
    jc_class *ck = g_class_class != NULL ? g_class_class : jc_class_for_name("java/lang/Class");
    if (ck == NULL) return 0;
    for (jc_class *cc = ck; cc; cc = cc->super) {
      if (cc == k || iface_is(cc, k)) return 1;
    }
    return builtin_implements(ck, k);
  }
  jc_class *c = ((jc_object *)(intptr_t)obj)->klass;
  if (c == k) return 1;
  if (k->kind == JC_KIND_ARRAY || c->kind == JC_KIND_ARRAY)
    return class_is_assignable(k, c);
  for (jc_class *cur = c; cur; cur = cur->super) {
    if (cur == k) return 1;
    if (iface_is(cur, k)) return 1;
  }
  return builtin_implements(c, k);
}

static int32_t natural_compare(int64_t a, int64_t b);

static int32_t w_cmp_natural(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return natural_compare(a, b);
}

static int32_t w_cmp_collator(int64_t self, int64_t a, int64_t b) {
  return jc_collator_compare(self, a, b);
}

static int32_t w_cmp_reverse(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return natural_compare(b, a);
}

static int32_t w_cmp_string_ci(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return jc_str_compareToIgnoreCase(a, b);
}

enum { CMP_KEY = 0, CMP_SUB = 1, CMP_NULLS = 2, CMP_NEGATE = 3 };

typedef struct jc_cmp_step {
  int32_t kind; /* CMP_* */
  int32_t aux;  /* KEY: 0 object/1 int/2 long; NULLS: 0 first/1 last */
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

static int64_t cmp_apply_long_key(int64_t fn, int64_t arg) {
  jc_class *iface = jc_class_for_name("java/util/function/ToLongFunction");
  void *p = jc_itab_lookup(jc_class_of(fn), iface, "applyAsLong", "(Ljava/lang/Object;)J");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, arg);
}
static int64_t cmp_apply_double_key(int64_t fn, int64_t arg) {
  jc_class *iface = jc_class_for_name("java/util/function/ToDoubleFunction");
  void *p = jc_itab_lookup(jc_class_of(fn), iface, "applyAsDouble", "(Ljava/lang/Object;)D");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, arg);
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
      if (s->aux == 3) {
        int64_t ka = cmp_apply_double_key(s->fn, a);
        int64_t kb = cmp_apply_double_key(s->fn, b);
        if (s->cmp != 0) return cmp_call(s->cmp, ka, kb);
        return jc_double_compare(ka, kb);
      }
      if (s->aux == 2) {
        int64_t ka = cmp_apply_long_key(s->fn, a);
        int64_t kb = cmp_apply_long_key(s->fn, b);
        if (s->cmp != 0) return cmp_call(s->cmp, ka, kb);
        return ka < kb ? -1 : (ka > kb ? 1 : 0);
      }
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

int64_t jc_doc_comparator_comparingLong(int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 2, fn, 0};
  return cmp_new_with(step);
}

int64_t jc_comparator_comparing_int(int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 1, fn, 0};
  return cmp_new_with(step);
}
int64_t jc_comparator_comparing_long(int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 2, fn, 0};
  return cmp_new_with(step);
}
int64_t jc_comparator_comparing_double(int64_t fn) {
  if (fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 3, fn, 0};
  return cmp_new_with(step);
}
int64_t jc_comparator_then_comparing_long(int64_t self, int64_t fn) {
  if (self == 0 || fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 2, fn, 0};
  return cmp_copy_append(self, step);
}
int64_t jc_comparator_then_comparing_double(int64_t self, int64_t fn) {
  if (self == 0 || fn == 0) jc_throw_null();
  jc_cmp_step step = {CMP_KEY, 3, fn, 0};
  return cmp_copy_append(self, step);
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

int64_t jc_string_ci_comparator(void) {
  static int64_t cache;
  if (cache == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/lang/String$CaseInsensitiveComparator"));
    cache = (int64_t)(intptr_t)o;
  }
  return cache;
}

int64_t jc_comparator_reverse(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Collections$ReverseComparator"));
  return (int64_t)(intptr_t)o;
}

int64_t jc_collections_reverse_order_cmp(int64_t cmp) {
  if (cmp == 0) return jc_comparator_reverse();
  return jc_comparator_reversed_cmp(cmp);
}

static int64_t w_map_get(int64_t m, int64_t k) { return jc_map_get(m, k); }
static int64_t w_map_put(int64_t m, int64_t k, int64_t v) { return jc_map_put(m, k, v); }
static int64_t w_map_contains(int64_t m, int64_t k) { return jc_map_contains(m, k); }
static int64_t w_map_remove(int64_t m, int64_t k) { return jc_map_remove(m, k); }
static int64_t w_map_size(int64_t m) { return jc_map_size(m); }
static int64_t w_map_isEmpty(int64_t m) { return jc_map_isEmpty(m); }
static int64_t w_map_clear(int64_t m) { jc_map_clear(m); return 0; }
static int64_t w_map_keySet(int64_t m) { return jc_map_keySet(m); }
static int64_t w_map_putAll(int64_t m, int64_t other) { return jc_map_put_all(m, other); }
static int64_t w_map_values(int64_t m) { return jc_map_values(m); }
static int32_t w_map_containsValue(int64_t m, int64_t v) { return jc_map_contains_value(m, v); }
static int64_t w_map_getOrDefault(int64_t m, int64_t k, int64_t d) { return jc_map_get_or(m, k, d); }
static int64_t w_map_putIfAbsent(int64_t m, int64_t k, int64_t v) { return jc_map_putIfAbsent(m, k, v); }
static int32_t w_map_remove_kv(int64_t m, int64_t k, int64_t v) { return jc_map_remove_kv(m, k, v); }
static int64_t w_map_replace(int64_t m, int64_t k, int64_t v) { return jc_map_replace(m, k, v); }
static int32_t w_map_replace_kvv(int64_t m, int64_t k, int64_t expect, int64_t v) { return jc_map_replace_kvv(m, k, expect, v); }
static int64_t w_map_computeIfAbsent(int64_t m, int64_t k, int64_t fn) { return jc_map_computeIfAbsent(m, k, fn); }
static int64_t w_map_computeIfPresent(int64_t m, int64_t k, int64_t fn) { return jc_map_computeIfPresent(m, k, fn); }
static int64_t w_map_compute(int64_t m, int64_t k, int64_t fn) { return jc_map_compute(m, k, fn); }
static int64_t w_map_merge(int64_t m, int64_t k, int64_t v, int64_t fn) { return jc_map_merge(m, k, v, fn); }
static int64_t w_map_forEach(int64_t m, int64_t fn) { jc_map_forEach(m, fn); return 0; }
static int64_t w_map_replaceAll(int64_t m, int64_t fn) { jc_map_replaceAll(m, fn); return 0; }
static int64_t w_map_toString(int64_t m) { return jc_map_to_string(m); }
static int32_t w_map_equals(int64_t a, int64_t b) { return jc_map_equals(a, b); }
static int32_t w_map_hashCode(int64_t m) { return jc_map_hashCode(m); }
static int64_t w_identity_apply(int64_t self, int64_t v) { (void)self; return v; }
static int32_t w_empty_enum_has(int64_t o) { (void)o; return 0; }
static int64_t w_empty_enum_next(int64_t o) { (void)o; return 0; }
static int32_t w_cmp_case_insensitive(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return jc_str_compareToIgnoreCase((int64_t)(a ? jc_obj_toString(a) : 0), (int64_t)(b ? jc_obj_toString(b) : 0));
}
static int64_t w_list_add(int64_t l, int64_t v) { return jc_list_add(l, v); }
static int64_t w_list_get(int64_t l, int64_t i) { return jc_list_get(l, (int32_t)i); }
static int64_t w_list_size(int64_t l) { return jc_list_size(l); }
static int64_t w_list_clear(int64_t l) { jc_list_init(l); return 0; }
static int64_t w_list_isEmpty(int64_t l) { return jc_list_size(l) == 0; }
static int64_t w_list_addAll(int64_t l, int64_t o) { return jc_list_addAll(l, o); }
static int64_t w_list_toArray(int64_t l, int64_t a) { return jc_list_to_array(l, a); }
static int64_t w_list_iterator(int64_t l) { return jc_list_iterator(l); }
static int64_t w_iterable_iterator(int64_t o) {
  jc_class *k = jc_class_of(o);
  if (k != NULL && (strcmp(k->name, "java/nio/file/Path") == 0 ||
                    strcmp(k->name, "jdk/nio/zipfs/ZipPath") == 0))
    return jc_path_iterator(o);
  return jc_coll_iterator(o);
}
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
static int64_t w_sb_compareTo(int64_t a, int64_t b) { return jc_sb_compareTo(a, b); }
static int64_t w_sb_append_seq_ret(int64_t sb, int64_t seq) { jc_sb_append_seq(sb, seq); return sb; }
static int64_t w_sb_append_seq_range_ret(int64_t sb, int64_t seq, int64_t start, int64_t end) {
  jc_sb_append_seq_range(sb, seq, (int32_t)start, (int32_t)end);
  return sb;
}
static int64_t w_sb_append_char_ret(int64_t sb, int64_t c) { jc_sb_append_char(sb, (int32_t)c); return sb; }
static int64_t w_cs_str_length(int64_t s) { return jc_str_length(s); }
static int64_t w_cs_str_charAt(int64_t s, int64_t i) { return jc_str_charAt(s, (int32_t)i); }
static int64_t w_cs_str_subSequence(int64_t s, int64_t b, int64_t e) { return jc_str_substring(s, (int32_t)b, (int32_t)e); }
static int64_t w_cs_sb_length(int64_t s) { return jc_sb_length(s); }
static int64_t w_cs_sb_charAt(int64_t s, int64_t i) { return jc_sb_char_at(s, (int32_t)i); }
static int64_t w_cs_sb_subSequence(int64_t s, int64_t b, int64_t e) { return jc_sb_substring(s, (int32_t)b, (int32_t)e); }
static int64_t w_datain_readBoolean(int64_t o) { return jc_dis_readBoolean(o); }
static int64_t w_datain_readByte(int64_t o) { return jc_dis_readByte(o); }
static int64_t w_datain_readUnsignedByte(int64_t o) { return jc_dis_readUnsignedByte(o); }
static int64_t w_datain_readShort(int64_t o) { return jc_dis_readShort(o); }
static int64_t w_datain_readUnsignedShort(int64_t o) { return jc_dis_readUnsignedShort(o); }
static int64_t w_datain_readChar(int64_t o) { return jc_dis_readChar(o); }
static int64_t w_datain_readInt(int64_t o) { return jc_dis_readInt(o); }
static int64_t w_datain_readLong(int64_t o) { return jc_dis_readLong(o); }
static int64_t w_datain_readFloat(int64_t o) { return jc_dis_readFloat(o); }
static int64_t w_datain_readDouble(int64_t o) { return jc_dis_readDouble(o); }
static int64_t w_datain_readFully(int64_t o, int64_t arr) { jc_dis_readFully(o, arr); return 0; }
static int64_t w_datain_readFullyRange(int64_t o, int64_t arr, int32_t off, int32_t len) { jc_dis_readFully_range(o, arr, off, len); return 0; }
static int64_t w_datain_readLine(int64_t o) { return jc_dis_readLine(o); }
static int64_t w_datain_readUTF(int64_t o) { return jc_dis_readUTF(o); }
static int64_t w_datain_skipBytes(int64_t o, int32_t n) { return jc_dis_skipBytes(o, n); }
static int64_t w_dataout_write1(int64_t o, int32_t v) { jc_dos_write1(o, v); return 0; }
static int64_t w_dataout_writeArr(int64_t o, int64_t arr) { jc_dos_write(o, arr, 0, -1); return 0; }
static int64_t w_dataout_writeRange(int64_t o, int64_t arr, int32_t off, int32_t len) { jc_dos_write(o, arr, off, len); return 0; }
static int64_t w_dataout_writeBoolean(int64_t o, int32_t v) { jc_dos_writeBoolean(o, v); return 0; }
static int64_t w_dataout_writeByte(int64_t o, int32_t v) { jc_dos_writeByte(o, v); return 0; }
static int64_t w_dataout_writeShort(int64_t o, int32_t v) { jc_dos_writeShort(o, v); return 0; }
static int64_t w_dataout_writeChar(int64_t o, int32_t v) { jc_dos_writeChar(o, v); return 0; }
static int64_t w_dataout_writeInt(int64_t o, int32_t v) { jc_dos_writeInt(o, v); return 0; }
static int64_t w_dataout_writeLong(int64_t o, int64_t v) { jc_dos_writeLong(o, v); return 0; }
static int64_t w_dataout_writeFloat(int64_t o, int64_t v) { jc_dos_writeFloat(o, v); return 0; }
static int64_t w_dataout_writeDouble(int64_t o, int64_t v) { jc_dos_writeDouble(o, v); return 0; }
static int64_t w_dataout_writeBytes(int64_t o, int64_t s) { jc_dos_writeBytes(o, s); return 0; }
static int64_t w_dataout_writeChars(int64_t o, int64_t s) { jc_dos_writeChars(o, s); return 0; }
static int64_t w_dataout_writeUTF(int64_t o, int64_t s) { jc_dos_writeUTF(o, s); return 0; }

static void w_threadgroup_uncaught(int64_t self, int64_t thread, int64_t exc) {
  jc_threadgroup_uncaughtException(self, thread, exc);
}
static int64_t w_path_compareTo(int64_t a, int64_t b) { return jc_path_compareTo(a, b); }
static int64_t w_filetime_compareTo(int64_t a, int64_t b) { return jc_filetime_compareTo(a, b); }
static int64_t w_principal_equals(int64_t a, int64_t b) { return jc_principal_equals(a, b); }
static int64_t w_principal_hashCode(int64_t a) { return jc_principal_hashCode(a); }

/* Native containers expose their JDK interfaces through this table. */
/* java.beans / javax.accessibility builtin interface implementations. */
int64_t jc_eventh_invoke(int64_t self, int64_t proxy, int64_t method, int64_t args);
void jc_pclp_propertyChange(int64_t o, int64_t evt);
void jc_vclp_vetoableChange(int64_t o, int64_t evt);
int64_t jc_bi_getBeanDescriptor(int64_t o);
int64_t jc_bi_getPropertyDescriptors(int64_t o);
int32_t jc_bi_getDefaultPropertyIndex(int64_t o);
int64_t jc_bi_getEventSetDescriptors(int64_t o);
int32_t jc_bi_getDefaultEventIndex(int64_t o);
int64_t jc_bi_getMethodDescriptors(int64_t o);
int64_t jc_bi_getAdditionalBeanInfo(int64_t o);
int64_t jc_bi_getIcon(int64_t o, int32_t idx);
int64_t jc_bi_default_nil0(int64_t o);
int64_t jc_bi_default_nil(int64_t o, int64_t arg);
int32_t jc_bi_default_neg1(int64_t o);
static int runtime_is_subclass(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super)
    if (strcmp(c->name, name) == 0) return 1;
  return 0;
}

static int64_t w_hostname_verify(int64_t self, int64_t host, int64_t session) {
  return jc_hostnameverifier_verify(self, host, session) ? 1 : 0;
}

static int64_t w_compare_string_obj(int64_t a, int64_t b) {
  return jc_str_compareTo(a, b);
}

static int64_t w_compare_natural_obj(int64_t a, int64_t b) {
  return natural_compare(a, b);
}

static int64_t w_compare_enum_obj(int64_t a, int64_t b) {
  return (int64_t)jc_enum_compareTo(a, b);
}

static int64_t w_compare_bigint_obj(int64_t a, int64_t b) {
  return (int64_t)jc_bigint_compareTo(a, b);
}

static int64_t w_compare_bigdec_obj(int64_t a, int64_t b) {
  return (int64_t)jc_bigdec_compareTo(a, b);
}

static int64_t w_compare_localdate_obj(int64_t a, int64_t b) {
  return (int64_t)jc_localdate_compareTo(a, b);
}

static int64_t w_compare_localtime_obj(int64_t a, int64_t b) {
  return (int64_t)jc_localtime_compareTo(a, b);
}

static int64_t w_compare_localdatetime_obj(int64_t a, int64_t b) {
  return (int64_t)jc_localdatetime_compareTo(a, b);
}

static int64_t w_compare_instant_obj(int64_t a, int64_t b) {
  return (int64_t)jc_instant_compareTo(a, b);
}

static int64_t w_compare_duration_obj(int64_t a, int64_t b) {
  return (int64_t)jc_duration_compareTo(a, b);
}

static int64_t w_compare_month_obj(int64_t a, int64_t b) {
  return (int64_t)jc_month_compareTo(a, b);
}

static int64_t w_compare_dow_obj(int64_t a, int64_t b) {
  return (int64_t)jc_dow_compareTo(a, b);
}

static int64_t w_compare_yearmonth_obj(int64_t a, int64_t b) {
  return (int64_t)jc_yearmonth_compareTo(a, b);
}

static int64_t w_compare_monthday_obj(int64_t a, int64_t b) {
  return (int64_t)jc_monthday_compareTo(a, b);
}

static int64_t w_bq_add(int64_t o, int64_t v) { return jc_bq_offer(o, v); }
static int64_t w_bq_offer(int64_t o, int64_t v) { return jc_bq_offer(o, v); }
static int64_t w_bq_put(int64_t o, int64_t v) { jc_bq_put(o, v); return 0; }
static int64_t w_bq_take(int64_t o) { return jc_bq_take(o); }
static int64_t w_bq_poll(int64_t o) { return jc_bq_poll(o); }
static int64_t w_bq_peek(int64_t o) { return jc_bq_peek(o); }
static int64_t w_bq_size(int64_t o) { return jc_bq_size(o); }
static int64_t w_bq_isEmpty(int64_t o) { return jc_bq_isEmpty(o); }
static int64_t w_bq_remove_obj(int64_t o, int64_t v) { return jc_bq_remove(o, v); }
static int64_t w_bq_clear(int64_t o) { jc_bq_clear(o); return 0; }
static int64_t w_bq_contains(int64_t o, int64_t v) { return jc_bq_contains(o, v); }

static void *builtin_iface_lookup(jc_class *k, jc_class *iface, const char *name, const char *desc) {

  if (!k || !iface) return NULL;
  const char *in = iface->name;
  if (strcmp(k->name, "jc/RunnableCallable") == 0 &&
      strcmp(in, "java/util/concurrent/Callable") == 0 && strcmp(name, "call") == 0)
    return (void *)jc_runnable_callable_call;
  if (strcmp(k->name, "jc/RandomIntSupplier") == 0 &&
      strcmp(in, "java/util/function/IntSupplier") == 0 && strcmp(name, "getAsInt") == 0)
    return (void *)jc_rg_supplier_int;
  if (strcmp(k->name, "jc/RandomLongSupplier") == 0 &&
      strcmp(in, "java/util/function/LongSupplier") == 0 && strcmp(name, "getAsLong") == 0)
    return (void *)jc_rg_supplier_long;
  if (strcmp(k->name, "jc/RandomDoubleSupplier") == 0 &&
      strcmp(in, "java/util/function/DoubleSupplier") == 0 && strcmp(name, "getAsDouble") == 0)
    return (void *)jc_rg_supplier_double;
  if (strncmp(k->name, "jdk/random/", 11) == 0 &&
      strncmp(in, "java/util/random/RandomGenerator", 32) == 0) {
    if (!strcmp(name, "nextLong") && !strcmp(desc, "()J")) return (void *)jc_rg_nextLong;
    if (!strcmp(name, "nextInt") && !strcmp(desc, "()I")) return (void *)jc_rg_nextInt;
    if (!strcmp(name, "nextBoolean") && !strcmp(desc, "()Z")) return (void *)jc_rg_nextBoolean;
    if (!strcmp(name, "nextDouble") && !strcmp(desc, "()D")) return (void *)jc_rg_nextDouble;
    if (!strcmp(name, "nextFloat") && !strcmp(desc, "()F")) return (void *)jc_rg_nextFloat;
    if (!strcmp(name, "nextGaussian") && !strcmp(desc, "()D")) return (void *)jc_rg_nextGaussian;
    if (!strcmp(name, "nextGaussian") && !strcmp(desc, "(DD)D")) return (void *)jc_rg_nextGaussian_scale;
    if (!strcmp(name, "nextExponential") && !strcmp(desc, "()D")) return (void *)jc_rg_nextExponential;
    if (!strcmp(name, "nextInt") && !strcmp(desc, "(I)I")) return (void *)jc_rg_nextInt_bound;
    if (!strcmp(name, "nextInt") && !strcmp(desc, "(II)I")) return (void *)jc_rg_nextInt_range;
    if (!strcmp(name, "nextLong") && !strcmp(desc, "(J)J")) return (void *)jc_rg_nextLong_bound;
    if (!strcmp(name, "nextLong") && !strcmp(desc, "(JJ)J")) return (void *)jc_rg_nextLong_range;
    if (!strcmp(name, "nextDouble") && !strcmp(desc, "(D)D")) return (void *)jc_rg_nextDouble_bound;
    if (!strcmp(name, "nextDouble") && !strcmp(desc, "(DD)D")) return (void *)jc_rg_nextDouble_range;
    if (!strcmp(name, "nextFloat") && !strcmp(desc, "(F)F")) return (void *)jc_rg_nextFloat_bound;
    if (!strcmp(name, "nextFloat") && !strcmp(desc, "(FF)F")) return (void *)jc_rg_nextFloat_range;
    if (!strcmp(name, "nextBytes") && !strcmp(desc, "([B)V")) return (void *)jc_rg_nextBytes;
    if (!strcmp(name, "isDeprecated") && !strcmp(desc, "()Z")) return (void *)jc_rg_is_deprecated;
    if (!strcmp(name, "ints") && !strcmp(desc, "()Ljava/util/stream/IntStream;")) return (void *)jc_rg_ints0;
    if (!strcmp(name, "ints") && !strcmp(desc, "(II)Ljava/util/stream/IntStream;")) return (void *)jc_rg_ints_range;
    if (!strcmp(name, "ints") && !strcmp(desc, "(J)Ljava/util/stream/IntStream;")) return (void *)jc_rg_ints_size;
    if (!strcmp(name, "ints") && !strcmp(desc, "(JII)Ljava/util/stream/IntStream;")) return (void *)jc_rg_ints_size_range;
    if (!strcmp(name, "longs") && !strcmp(desc, "()Ljava/util/stream/LongStream;")) return (void *)jc_rg_longs0;
    if (!strcmp(name, "longs") && !strcmp(desc, "(JJ)Ljava/util/stream/LongStream;")) return (void *)jc_rg_longs_range;
    if (!strcmp(name, "longs") && !strcmp(desc, "(J)Ljava/util/stream/LongStream;")) return (void *)jc_rg_longs_size;
    if (!strcmp(name, "longs") && !strcmp(desc, "(JJJ)Ljava/util/stream/LongStream;")) return (void *)jc_rg_longs_size_range;
    if (!strcmp(name, "doubles") && !strcmp(desc, "()Ljava/util/stream/DoubleStream;")) return (void *)jc_rg_doubles0;
    if (!strcmp(name, "doubles") && !strcmp(desc, "(DD)Ljava/util/stream/DoubleStream;")) return (void *)jc_rg_doubles_range;
    if (!strcmp(name, "doubles") && !strcmp(desc, "(J)Ljava/util/stream/DoubleStream;")) return (void *)jc_rg_doubles_size;
    if (!strcmp(name, "doubles") && !strcmp(desc, "(JDD)Ljava/util/stream/DoubleStream;")) return (void *)jc_rg_doubles_size_range;
    if (!strcmp(name, "split") && !strcmp(desc, "()Ljava/util/random/RandomGenerator$SplittableGenerator;")) return (void *)jc_rg_split;
    if (!strcmp(name, "split") && !strcmp(desc, "(Ljava/util/random/RandomGenerator$SplittableGenerator;)Ljava/util/random/RandomGenerator$SplittableGenerator;")) return (void *)jc_rg_split_source;
    if (!strcmp(name, "split") && !strcmp(desc, "(Ljava/util/random/RandomGenerator$SplittableGenerator;J)Ljava/util/random/RandomGenerator$SplittableGenerator;")) return (void *)jc_rg_split_brine;
    if (!strcmp(name, "copy") && !strcmp(desc, "()Ljava/util/random/RandomGenerator$JumpableGenerator;")) return (void *)jc_rg_copy;
    if (!strcmp(name, "copy") && !strcmp(desc, "()Ljava/util/random/RandomGenerator$LeapableGenerator;")) return (void *)jc_rg_copy;
    if (!strcmp(name, "jump") && !strcmp(desc, "()V")) return (void *)jc_rg_jump;
    if (!strcmp(name, "leap") && !strcmp(desc, "()V")) return (void *)jc_rg_leap;
    if (!strcmp(name, "jumpDistance") && !strcmp(desc, "()D")) return (void *)jc_rg_jumpDistance;
    if (!strcmp(name, "leapDistance") && !strcmp(desc, "()D")) return (void *)jc_rg_leapDistance;
  }
  if (strcmp(in, "java/io/ObjectInputFilter$FilterInfo") == 0 &&
      strcmp(k->name, "jc/SerFilterInfo") == 0) {
    if (strcmp(name, "serialClass") == 0) return (void *)jc_ser_filter_info_serialClass;
    if (strcmp(name, "arrayLength") == 0) return (void *)jc_ser_filter_info_arrayLength;
    if (strcmp(name, "depth") == 0) return (void *)jc_ser_filter_info_depth;
    if (strcmp(name, "references") == 0) return (void *)jc_ser_filter_info_references;
    if (strcmp(name, "streamBytes") == 0) return (void *)jc_ser_filter_info_streamBytes;
  }
  if (strcmp(in, "java/io/ObjectInputFilter") == 0 &&
      strcmp(k->name, "jc/SerFilterImpl") == 0 &&
      strcmp(name, "checkInput") == 0) {
    return (void *)jc_ser_filter_impl_checkInput;
  }
  if (strcmp(k->name, "jc/KeyManagerImpl") == 0 &&
      (strcmp(in, "javax/net/ssl/X509KeyManager") == 0 || strcmp(in, "javax/net/ssl/KeyManager") == 0)) {
    if (strcmp(name, "getCertificateChain") == 0) return (void *)jc_keymgr_getCertificateChain;
    if (strcmp(name, "getPrivateKey") == 0) return (void *)jc_keymgr_getPrivateKey;
    if (strcmp(name, "getServerAliases") == 0) return (void *)jc_keymgr_getServerAliases;
    if (strcmp(name, "getClientAliases") == 0) return (void *)jc_keymgr_getClientAliases;
    if (strcmp(name, "chooseServerAlias") == 0) return (void *)jc_keymgr_chooseServerAlias;
    if (strcmp(name, "chooseClientAlias") == 0) return (void *)jc_keymgr_chooseClientAlias;
  }
  if (strcmp(k->name, "javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier") == 0 &&
      strcmp(in, "javax/net/ssl/HostnameVerifier") == 0 && strcmp(name, "verify") == 0)
    return (void *)w_hostname_verify;
  if (strcmp(in, "java/lang/reflect/InvocationHandler") == 0 &&
      strcmp(k->name, "com/sun/jna/JnaHandler") == 0 &&
      strcmp(name, "invoke") == 0)
    return (void *)jc_jna_proxy_invoke;
  if (strcmp(in, "java/lang/reflect/InvocationHandler") == 0 &&
      strcmp(k->name, "java/beans/EventHandler") == 0 &&
      strcmp(name, "invoke") == 0)
    return (void *)jc_eventh_invoke;
  if (strcmp(in, "java/beans/PropertyChangeListener") == 0 &&
      strcmp(k->name, "java/beans/PropertyChangeListenerProxy") == 0 &&
      strcmp(name, "propertyChange") == 0)
    return (void *)jc_pclp_propertyChange;
  if (strcmp(in, "java/beans/VetoableChangeListener") == 0 &&
      strcmp(k->name, "java/beans/VetoableChangeListenerProxy") == 0 &&
      strcmp(name, "vetoableChange") == 0)
    return (void *)jc_vclp_vetoableChange;
  if (strcmp(in, "java/beans/BeanInfo") == 0) {
    int generic = runtime_is_subclass(k, "java/beans/GenericBeanInfo");
    int simple = runtime_is_subclass(k, "java/beans/SimpleBeanInfo");
    if (generic) {
      if (strcmp(name, "getBeanDescriptor") == 0) return (void *)jc_bi_getBeanDescriptor;
      if (strcmp(name, "getPropertyDescriptors") == 0) return (void *)jc_bi_getPropertyDescriptors;
      if (strcmp(name, "getDefaultPropertyIndex") == 0) return (void *)jc_bi_getDefaultPropertyIndex;
      if (strcmp(name, "getEventSetDescriptors") == 0) return (void *)jc_bi_getEventSetDescriptors;
      if (strcmp(name, "getDefaultEventIndex") == 0) return (void *)jc_bi_getDefaultEventIndex;
      if (strcmp(name, "getMethodDescriptors") == 0) return (void *)jc_bi_getMethodDescriptors;
      if (strcmp(name, "getAdditionalBeanInfo") == 0) return (void *)jc_bi_getAdditionalBeanInfo;
      if (strcmp(name, "getIcon") == 0) return (void *)jc_bi_getIcon;
    } else if (simple) {
      if (strcmp(name, "getDefaultPropertyIndex") == 0 ||
          strcmp(name, "getDefaultEventIndex") == 0)
        return (void *)jc_bi_default_neg1;
      if (strcmp(name, "getIcon") == 0) return (void *)jc_bi_default_nil;
      return (void *)jc_bi_default_nil0;
    }
  }
  if (strcmp(k->name, "jc/CfTask") == 0 && strcmp(in, "java/lang/Runnable") == 0 &&
      strcmp(name, "run") == 0 && strcmp(desc, "()V") == 0) {
    return (void *)jc_cf_task_run;
  }
  if (strcmp(k->name, "jc/Task") == 0 && strcmp(in, "java/lang/Runnable") == 0 &&
      strcmp(name, "run") == 0 && strcmp(desc, "()V") == 0) {
    return (void *)jc_task_run;
  }
  if (strcmp(k->name, "jc/Task") == 0 && strcmp(in, "java/util/concurrent/Callable") == 0 &&
      strcmp(name, "call") == 0 && strcmp(desc, "()Ljava/lang/Object;") == 0) {
    return (void *)jc_task_call;
  }
  if ((strcmp(k->name, "jc/VirtualThreadBuilder") == 0 ||
       strcmp(k->name, "jc/PlatformThreadBuilder") == 0) &&
      strcmp(in, "java/util/concurrent/ThreadFactory") == 0 &&
      strcmp(name, "newThread") == 0 &&
      strcmp(desc, "(Ljava/lang/Runnable;)Ljava/lang/Thread;") == 0) {
    return (void *)jc_threadfactory_newThread;
  }
  if (strcmp(k->name, "jc/Subtask") == 0 &&
      strcmp(in, "java/util/concurrent/StructuredTaskScope$Subtask") == 0) {
    if (strcmp(name, "task") == 0) return (void *)jc_subtask_task;
    if (strcmp(name, "state") == 0) return (void *)jc_subtask_state;
    if (strcmp(name, "get") == 0) return (void *)jc_subtask_get;
    if (strcmp(name, "exception") == 0) return (void *)jc_subtask_exception;
  }
  if (strcmp(k->name, "jc/Subtask") == 0 &&
      strcmp(in, "java/util/function/Supplier") == 0 &&
      strcmp(name, "get") == 0 && strcmp(desc, "()Ljava/lang/Object;") == 0) {
    return (void *)jc_subtask_get;
  }
  if (strcmp(in, "java/util/logging/LoggingMXBean") == 0 &&
      strcmp(k->name, "java/util/logging/Logging") == 0) {
    if (strcmp(name, "getLoggerNames") == 0) return (void *)jc_log_mx_getLoggerNames;
    if (strcmp(name, "getLoggerLevel") == 0) return (void *)jc_log_mx_getLoggerLevel;
    if (strcmp(name, "setLoggerLevel") == 0) return (void *)jc_log_mx_setLoggerLevel;
    if (strcmp(name, "getParentLoggerName") == 0) return (void *)jc_log_mx_getParentLoggerName;
  }
  if (strcmp(in, "java/lang/Iterable") == 0 && strcmp(name, "iterator") == 0 &&
      strcmp(desc, "()Ljava/util/Iterator;") == 0) {
    for (jc_class *c = k; c != NULL; c = c->super) {
      if (c->name != NULL && strcmp(c->name, "java/sql/SQLException") == 0) {
        return (void *)jc_sqlexc_iterator;
      }
    }
  }
  if (k->name != NULL && strcmp(k->name, "javax/sql/rowset/RowSetMetaDataImpl") == 0 &&
      (strcmp(in, "java/sql/ResultSetMetaData") == 0 || strcmp(in, "javax/sql/RowSetMetaData") == 0)) {
    if (strcmp(name, "getColumnCount") == 0) return (void *)jc_rowsetmeta_getColumnCount;
    if (strcmp(name, "setColumnCount") == 0) return (void *)jc_rowsetmeta_setColumnCount;
    if (strcmp(name, "getColumnName") == 0) return (void *)jc_rowsetmeta_getColumnName;
    if (strcmp(name, "setColumnName") == 0) return (void *)jc_rowsetmeta_setColumnName;
    if (strcmp(name, "getColumnLabel") == 0) return (void *)jc_rowsetmeta_getColumnLabel;
    if (strcmp(name, "setColumnLabel") == 0) return (void *)jc_rowsetmeta_setColumnLabel;
    if (strcmp(name, "getColumnType") == 0) return (void *)jc_rowsetmeta_getColumnType;
    if (strcmp(name, "setColumnType") == 0) return (void *)jc_rowsetmeta_setColumnType;
    if (strcmp(name, "getColumnTypeName") == 0) return (void *)jc_rowsetmeta_getColumnTypeName;
    if (strcmp(name, "setColumnTypeName") == 0) return (void *)jc_rowsetmeta_setColumnTypeName;
    if (strcmp(name, "getColumnClassName") == 0) return (void *)jc_rowsetmeta_getColumnClassName;
    if (strcmp(name, "getColumnDisplaySize") == 0) return (void *)jc_rowsetmeta_getColumnDisplaySize;
    if (strcmp(name, "setColumnDisplaySize") == 0) return (void *)jc_rowsetmeta_setColumnDisplaySize;
    if (strcmp(name, "getPrecision") == 0) return (void *)jc_rowsetmeta_getPrecision;
    if (strcmp(name, "setPrecision") == 0) return (void *)jc_rowsetmeta_setPrecision;
    if (strcmp(name, "getScale") == 0) return (void *)jc_rowsetmeta_getScale;
    if (strcmp(name, "setScale") == 0) return (void *)jc_rowsetmeta_setScale;
    if (strcmp(name, "isNullable") == 0) return (void *)jc_rowsetmeta_isNullable;
    if (strcmp(name, "setNullable") == 0) return (void *)jc_rowsetmeta_setNullable;
    if (strcmp(name, "getCatalogName") == 0) return (void *)jc_rowsetmeta_getCatalogName;
    if (strcmp(name, "setCatalogName") == 0) return (void *)jc_rowsetmeta_setCatalogName;
    if (strcmp(name, "getSchemaName") == 0) return (void *)jc_rowsetmeta_getSchemaName;
    if (strcmp(name, "setSchemaName") == 0) return (void *)jc_rowsetmeta_setSchemaName;
    if (strcmp(name, "getTableName") == 0) return (void *)jc_rowsetmeta_getTableName;
    if (strcmp(name, "setTableName") == 0) return (void *)jc_rowsetmeta_setTableName;
    if (strcmp(name, "isAutoIncrement") == 0) return (void *)jc_rowsetmeta_isAutoIncrement;
    if (strcmp(name, "setAutoIncrement") == 0) return (void *)jc_rowsetmeta_setAutoIncrement;
    if (strcmp(name, "isCaseSensitive") == 0) return (void *)jc_rowsetmeta_isCaseSensitive;
    if (strcmp(name, "setCaseSensitive") == 0) return (void *)jc_rowsetmeta_setCaseSensitive;
    if (strcmp(name, "isCurrency") == 0) return (void *)jc_rowsetmeta_isCurrency;
    if (strcmp(name, "setCurrency") == 0) return (void *)jc_rowsetmeta_setCurrency;
    if (strcmp(name, "isSearchable") == 0) return (void *)jc_rowsetmeta_isSearchable;
    if (strcmp(name, "setSearchable") == 0) return (void *)jc_rowsetmeta_setSearchable;
    if (strcmp(name, "isSigned") == 0) return (void *)jc_rowsetmeta_isSigned;
    if (strcmp(name, "setSigned") == 0) return (void *)jc_rowsetmeta_setSigned;
    if (strcmp(name, "isReadOnly") == 0) return (void *)jc_rowsetmeta_isReadOnly;
    if (strcmp(name, "isWritable") == 0) return (void *)jc_rowsetmeta_isWritable;
    if (strcmp(name, "isDefinitelyWritable") == 0) return (void *)jc_rowsetmeta_isDefinitelyWritable;
  }
  if (strcmp(in, "java/sql/SQLType") == 0 && k->name != NULL &&
      strcmp(k->name, "java/sql/JDBCType") == 0) {
    if (strcmp(name, "getName") == 0) return (void *)jc_jdbctype_getName;
    if (strcmp(name, "getVendor") == 0) return (void *)jc_jdbctype_getVendor;
    if (strcmp(name, "getVendorTypeNumber") == 0) return (void *)jc_jdbctype_getVendorTypeNumber;
  }
  if (strcmp(k->name, "jc/SignalDefaultHandler") == 0 &&
      strcmp(in, "sun/misc/SignalHandler") == 0 &&
      strcmp(name, "handle") == 0 &&
      strcmp(desc, "(Lsun/misc/Signal;)V") == 0) {
    return (void *)jc_sun_signal_default_handle;
  }
  if (strcmp(k->name, "jc/SignalTermHandler") == 0 &&
      strcmp(in, "sun/misc/SignalHandler") == 0 &&
      strcmp(name, "handle") == 0 &&
      strcmp(desc, "(Lsun/misc/Signal;)V") == 0) {
    return (void *)jc_sun_signal_term_handle;
  }
  if (!strcmp(k->name, "jc/JmxListener") && !strcmp(in, "javax/management/NotificationListener") &&
      !strcmp(name, "handleNotification") && !strcmp(desc, "(Ljavax/management/Notification;Ljava/lang/Object;)V")) {
    return (void *)jc_jmx_listener_handle;
  }
  if (!strcmp(k->name, "jc/JmxRemoteNotifyListener") && !strcmp(in, "javax/management/NotificationListener") &&
      !strcmp(name, "handleNotification") && !strcmp(desc, "(Ljavax/management/Notification;Ljava/lang/Object;)V")) {
    return (void *)jc_jmx_remote_bridge_handle;
  }
  if (strcmp(in, "java/lang/Thread$UncaughtExceptionHandler") == 0 &&
      strcmp(name, "uncaughtException") == 0 &&
      strcmp(desc, "(Ljava/lang/Thread;Ljava/lang/Throwable;)V") == 0) {
    if (strcmp(k->name, "java/lang/ThreadGroup") == 0) return (void *)w_threadgroup_uncaught;
  }
  if (strcmp(in, "java/lang/Comparable") == 0 && strcmp(name, "compareTo") == 0) {
    if (strcmp(k->name, "java/lang/String") == 0) return (void *)w_compare_string_obj;
    if (strcmp(k->name, "java/nio/file/Path") == 0 ||
        strcmp(k->name, "jdk/nio/zipfs/ZipPath") == 0) return (void *)w_path_compareTo;
    if (strcmp(k->name, "java/nio/file/attribute/FileTime") == 0) return (void *)w_filetime_compareTo;
    if (strcmp(k->name, "java/lang/StringBuilder") == 0 ||
        strcmp(k->name, "java/lang/StringBuffer") == 0) return (void *)w_sb_compareTo;
    if (strcmp(k->name, "java/lang/Enum") == 0) return (void *)w_compare_enum_obj;
    if (strcmp(k->name, "java/lang/Integer") == 0 || strcmp(k->name, "java/lang/Long") == 0 ||
        strcmp(k->name, "java/lang/Short") == 0 || strcmp(k->name, "java/lang/Byte") == 0 ||
        strcmp(k->name, "java/lang/Character") == 0 || strcmp(k->name, "java/lang/Boolean") == 0 ||
        strcmp(k->name, "java/lang/Float") == 0 || strcmp(k->name, "java/lang/Double") == 0)
      return (void *)w_compare_natural_obj;
    if (strcmp(k->name, "java/math/BigInteger") == 0) return (void *)w_compare_bigint_obj;
    if (strcmp(k->name, "java/math/BigDecimal") == 0) return (void *)w_compare_bigdec_obj;
    if (strcmp(k->name, "java/time/LocalDate") == 0) return (void *)w_compare_localdate_obj;
    if (strcmp(k->name, "java/time/LocalTime") == 0) return (void *)w_compare_localtime_obj;
    if (strcmp(k->name, "java/time/LocalDateTime") == 0) return (void *)w_compare_localdatetime_obj;
    if (strcmp(k->name, "java/time/Instant") == 0) return (void *)w_compare_instant_obj;
    if (strcmp(k->name, "java/time/Duration") == 0) return (void *)w_compare_duration_obj;
    if (strcmp(k->name, "java/time/Month") == 0) return (void *)w_compare_month_obj;
    if (strcmp(k->name, "java/time/DayOfWeek") == 0) return (void *)w_compare_dow_obj;
    if (strcmp(k->name, "java/time/YearMonth") == 0) return (void *)w_compare_yearmonth_obj;
    if (strcmp(k->name, "java/time/MonthDay") == 0) return (void *)w_compare_monthday_obj;
  }
  if (strcmp(in, "java/lang/Object") == 0) {
    if (strcmp(name, "equals") == 0 && strstr(k->name, "Principal")) return (void *)w_principal_equals;
    if (strcmp(name, "hashCode") == 0 && strstr(k->name, "Principal")) return (void *)w_principal_hashCode;
  }
  if (strcmp(k->name, "jc/PkixTrustManager") == 0 &&
      strcmp(in, "javax/net/ssl/X509TrustManager") == 0) {
    if (strcmp(name, "getAcceptedIssuers") == 0 &&
        strcmp(desc, "()[Ljava/security/cert/X509Certificate;") == 0)
      return (void *)jc_tm_getAcceptedIssuers;
    if (strcmp(name, "checkServerTrusted") == 0 &&
        strcmp(desc, "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V") == 0)
      return (void *)jc_tm_checkServerTrusted;
    if (strcmp(name, "checkClientTrusted") == 0 &&
        strcmp(desc, "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V") == 0)
      return (void *)jc_tm_checkClientTrusted;
  }
  if (strcmp(in, "java/lang/Iterable") == 0 && strcmp(name, "iterator") == 0)
    return (void *)w_iterable_iterator;
  if (strcmp(in, "java/lang/Appendable") == 0 &&
      (strcmp(k->name, "java/lang/StringBuilder") == 0 ||
       strcmp(k->name, "java/lang/StringBuffer") == 0) &&
      strcmp(name, "append") == 0) {
    if (strcmp(desc, "(Ljava/lang/CharSequence;)Ljava/lang/Appendable;") == 0)
      return (void *)w_sb_append_seq_ret;
    if (strcmp(desc, "(Ljava/lang/CharSequence;II)Ljava/lang/Appendable;") == 0)
      return (void *)w_sb_append_seq_range_ret;
    if (strcmp(desc, "(C)Ljava/lang/Appendable;") == 0)
      return (void *)w_sb_append_char_ret;
  }
  if (strcmp(in, "java/lang/CharSequence") == 0) {
    int isStr = strcmp(k->name, "java/lang/String") == 0;
    int isSb = strcmp(k->name, "java/lang/StringBuilder") == 0 ||
               strcmp(k->name, "java/lang/StringBuffer") == 0;
    if (isStr) {
      if (strcmp(name, "length") == 0 && strcmp(desc, "()I") == 0) return (void *)w_cs_str_length;
      if (strcmp(name, "charAt") == 0 && strcmp(desc, "(I)C") == 0) return (void *)w_cs_str_charAt;
      if (strcmp(name, "subSequence") == 0 && strcmp(desc, "(II)Ljava/lang/CharSequence;") == 0)
        return (void *)w_cs_str_subSequence;
      if (strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0)
        return (void *)jc_str_toString;
    }
    if (isSb) {
      if (strcmp(name, "length") == 0 && strcmp(desc, "()I") == 0) return (void *)w_cs_sb_length;
      if (strcmp(name, "charAt") == 0 && strcmp(desc, "(I)C") == 0) return (void *)w_cs_sb_charAt;
      if (strcmp(name, "subSequence") == 0 && strcmp(desc, "(II)Ljava/lang/CharSequence;") == 0)
        return (void *)w_cs_sb_subSequence;
      if (strcmp(name, "toString") == 0 && strcmp(desc, "()Ljava/lang/String;") == 0)
        return (void *)jc_sb_to_string;
    }
  }
  int isMap = strcmp(in, "java/util/Map") == 0 || strcmp(in, "java/util/SequencedMap") == 0 ||
              strcmp(in, "java/util/concurrent/ConcurrentMap") == 0 ||
              strcmp(in, "java/util/SortedMap") == 0 ||
              strcmp(in, "java/util/NavigableMap") == 0 ||
              strcmp(in, "java/util/concurrent/ConcurrentNavigableMap") == 0;
  int isList = strcmp(in, "java/util/List") == 0 || strcmp(in, "java/util/Collection") == 0;
  int isSet = strcmp(in, "java/util/Set") == 0 || strcmp(in, "java/util/SequencedSet") == 0;
  int isIter = strcmp(in, "java/util/Iterator") == 0;
  if (isMap) {
    int is_chm = class_hierarchy_has(k, "java/util/concurrent/ConcurrentHashMap");
    if (strcmp(name, "get") == 0) return is_chm ? (void *)jc_chm_get : (void *)w_map_get;
    if (strcmp(name, "put") == 0) return is_chm ? (void *)jc_chm_put : (void *)w_map_put;
    if (strcmp(name, "putAll") == 0) return (void *)w_map_putAll;
    if (strcmp(name, "containsKey") == 0) return is_chm ? (void *)jc_chm_contains : (void *)w_map_contains;
    if (strcmp(name, "containsValue") == 0) return (void *)w_map_containsValue;
    if (strcmp(name, "remove") == 0) {
      if (strcmp(desc, "(Ljava/lang/Object;Ljava/lang/Object;)Z") == 0)
        return is_chm ? (void *)jc_chm_remove_kv : (void *)w_map_remove_kv;
      return is_chm ? (void *)jc_chm_remove : (void *)w_map_remove;
    }
    if (strcmp(name, "size") == 0) return is_chm ? (void *)jc_chm_size : (void *)w_map_size;
    if (strcmp(name, "isEmpty") == 0) return is_chm ? (void *)jc_chm_isEmpty : (void *)w_map_isEmpty;
    if (strcmp(name, "clear") == 0) return is_chm ? (void *)jc_chm_clear : (void *)w_map_clear;
    if (strcmp(name, "keySet") == 0) return is_chm ? (void *)jc_chm_keySet : (void *)w_map_keySet;
    if (strcmp(name, "entrySet") == 0) return is_chm ? (void *)jc_chm_entrySet : (void *)w_map_entrySet;
    if (strcmp(name, "values") == 0) return is_chm ? (void *)jc_chm_values : (void *)w_map_values;
    if (strcmp(name, "getOrDefault") == 0) return is_chm ? (void *)jc_chm_getOrDefault : (void *)w_map_getOrDefault;
    if (strcmp(name, "putIfAbsent") == 0) return is_chm ? (void *)jc_chm_putIfAbsent : (void *)w_map_putIfAbsent;
    if (strcmp(name, "replace") == 0) {
      if (strcmp(desc, "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z") == 0)
        return is_chm ? (void *)jc_chm_replace_kvv : (void *)w_map_replace_kvv;
      return is_chm ? (void *)jc_chm_replace_kv : (void *)w_map_replace;
    }
    if (strcmp(name, "computeIfAbsent") == 0) return is_chm ? (void *)jc_chm_computeIfAbsent : (void *)w_map_computeIfAbsent;
    if (strcmp(name, "computeIfPresent") == 0) return is_chm ? (void *)jc_chm_computeIfPresent : (void *)w_map_computeIfPresent;
    if (strcmp(name, "compute") == 0) return is_chm ? (void *)jc_chm_compute : (void *)w_map_compute;
    if (strcmp(name, "merge") == 0) return is_chm ? (void *)jc_chm_merge : (void *)w_map_merge;
    if (strcmp(name, "forEach") == 0) return (void *)w_map_forEach;
    if (strcmp(name, "replaceAll") == 0) return (void *)w_map_replaceAll;
    if (strcmp(name, "toString") == 0) return (void *)w_map_toString;
    if (strcmp(name, "equals") == 0) return (void *)w_map_equals;
    if (strcmp(name, "hashCode") == 0) return (void *)w_map_hashCode;
  }
  if ((strcmp(in, "java/util/SortedMap") == 0 ||
       strcmp(in, "java/util/NavigableMap") == 0) &&
      strcmp(name, "comparator") == 0 &&
      strcmp(desc, "()Ljava/util/Comparator;") == 0) {
    return (void *)jc_tree_comparator;
  }
  if (strcmp(in, "java/util/Comparator") == 0 && strcmp(name, "compare") == 0) {
    if (strcmp(k->name, "jc/CaseInsensitiveComparator") == 0) return (void *)w_cmp_case_insensitive;
    if (strcmp(k->name, "java/util/Collections$ReverseComparator") == 0) return (void *)w_cmp_reverse;
    if (strcmp(k->name, "java/util/Collections$NaturalComparator") == 0) return (void *)w_cmp_natural;
    if (strcmp(k->name, "java/lang/String$CaseInsensitiveComparator") == 0) return (void *)w_cmp_string_ci;
    if (strcmp(k->name, "java/text/Collator") == 0 || strcmp(k->name, "java/text/RuleBasedCollator") == 0) {
      return (void *)w_cmp_collator;
    }
  }
  if ((strcmp(in, "java/util/function/Function") == 0 ||
       strcmp(in, "java/util/function/UnaryOperator") == 0 ||
       strcmp(in, "java/util/function/BiFunction") == 0) &&
      strcmp(name, "apply") == 0 &&
      strcmp(k->name, "jc/FunctionIdentity") == 0) {
    return (void *)w_identity_apply;
  }
  if (strcmp(in, "java/util/Enumeration") == 0 && strcmp(k->name, "java/util/Enumeration") == 0) {
    if (strcmp(name, "hasMoreElements") == 0) return (void *)w_empty_enum_has;
    if (strcmp(name, "nextElement") == 0) return (void *)w_empty_enum_next;
  }
  if (strcmp(in, "java/util/Map$Entry") == 0) {
    if (strcmp(name, "getKey") == 0) return (void *)w_entry_getKey;
    if (strcmp(name, "getValue") == 0) return (void *)w_entry_getValue;
    if (strcmp(name, "setValue") == 0) return (void *)w_entry_setValue;
  }
  if (strcmp(in, "java/security/Principal") == 0 && strcmp(name, "getName") == 0) {
    return (void *)jc_sign_principal_getName;
  }
  if (strcmp(in, "java/io/DataInput") == 0 && strcmp(k->name, "java/io/DataInputStream") == 0) {
    if (strcmp(name, "readBoolean") == 0) return (void *)w_datain_readBoolean;
    if (strcmp(name, "readByte") == 0) return (void *)w_datain_readByte;
    if (strcmp(name, "readUnsignedByte") == 0) return (void *)w_datain_readUnsignedByte;
    if (strcmp(name, "readShort") == 0) return (void *)w_datain_readShort;
    if (strcmp(name, "readUnsignedShort") == 0) return (void *)w_datain_readUnsignedShort;
    if (strcmp(name, "readChar") == 0) return (void *)w_datain_readChar;
    if (strcmp(name, "readInt") == 0) return (void *)w_datain_readInt;
    if (strcmp(name, "readLong") == 0) return (void *)w_datain_readLong;
    if (strcmp(name, "readFloat") == 0) return (void *)w_datain_readFloat;
    if (strcmp(name, "readDouble") == 0) return (void *)w_datain_readDouble;
    if (strcmp(name, "readFully") == 0) {
      if (strcmp(desc, "([B)V") == 0) return (void *)w_datain_readFully;
      return (void *)w_datain_readFullyRange;
    }
    if (strcmp(name, "readLine") == 0) return (void *)w_datain_readLine;
    if (strcmp(name, "readUTF") == 0) return (void *)w_datain_readUTF;
    if (strcmp(name, "skipBytes") == 0) return (void *)w_datain_skipBytes;
  }
  if (strcmp(in, "java/io/DataOutput") == 0 && strcmp(k->name, "java/io/DataOutputStream") == 0) {
    if (strcmp(name, "write") == 0) {
      if (strcmp(desc, "(I)V") == 0) return (void *)w_dataout_write1;
      if (strcmp(desc, "([B)V") == 0) return (void *)w_dataout_writeArr;
      return (void *)w_dataout_writeRange;
    }
    if (strcmp(name, "writeBoolean") == 0) return (void *)w_dataout_writeBoolean;
    if (strcmp(name, "writeByte") == 0) return (void *)w_dataout_writeByte;
    if (strcmp(name, "writeShort") == 0) return (void *)w_dataout_writeShort;
    if (strcmp(name, "writeChar") == 0) return (void *)w_dataout_writeChar;
    if (strcmp(name, "writeInt") == 0) return (void *)w_dataout_writeInt;
    if (strcmp(name, "writeLong") == 0) return (void *)w_dataout_writeLong;
    if (strcmp(name, "writeFloat") == 0) return (void *)w_dataout_writeFloat;
    if (strcmp(name, "writeDouble") == 0) return (void *)w_dataout_writeDouble;
    if (strcmp(name, "writeBytes") == 0) return (void *)w_dataout_writeBytes;
    if (strcmp(name, "writeChars") == 0) return (void *)w_dataout_writeChars;
    if (strcmp(name, "writeUTF") == 0) return (void *)w_dataout_writeUTF;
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
  int queueIface = strcmp(in, "java/util/Queue") == 0 ||
                   strcmp(in, "java/util/concurrent/BlockingQueue") == 0 ||
                   strcmp(in, "java/util/concurrent/BlockingDeque") == 0 ||
                   strcmp(in, "java/util/concurrent/TransferQueue") == 0;
  int bqClass = strcmp(k->name, "java/util/concurrent/LinkedBlockingQueue") == 0 ||
                strcmp(k->name, "java/util/concurrent/ArrayBlockingQueue") == 0;
  if ((queueIface || isList) && bqClass) {
    if (strcmp(name, "add") == 0 || strcmp(name, "offer") == 0) {
      if (strcmp(desc, "(Ljava/lang/Object;)Z") == 0) return (void *)w_bq_add;
      if (strcmp(desc, "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z") == 0) return (void *)jc_bq_offer_timeout;
    }
    if (strcmp(name, "put") == 0 && strcmp(desc, "(Ljava/lang/Object;)V") == 0) return (void *)w_bq_put;
    if (strcmp(name, "take") == 0 && strcmp(desc, "()Ljava/lang/Object;") == 0) return (void *)w_bq_take;
    if (strcmp(name, "poll") == 0) {
      if (strcmp(desc, "()Ljava/lang/Object;") == 0) return (void *)w_bq_poll;
      if (strcmp(desc, "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;") == 0) return (void *)jc_bq_poll_timeout;
    }
    if ((strcmp(name, "peek") == 0 || strcmp(name, "element") == 0) &&
        strcmp(desc, "()Ljava/lang/Object;") == 0) return (void *)w_bq_peek;
    if (strcmp(name, "remove") == 0) {
      if (strcmp(desc, "()Ljava/lang/Object;") == 0) return (void *)w_bq_poll;
      if (strcmp(desc, "(Ljava/lang/Object;)Z") == 0) return (void *)w_bq_remove_obj;
    }
    if (strcmp(name, "size") == 0 && strcmp(desc, "()I") == 0) return (void *)w_bq_size;
    if (strcmp(name, "isEmpty") == 0 && strcmp(desc, "()Z") == 0) return (void *)w_bq_isEmpty;
    if (strcmp(name, "clear") == 0 && strcmp(desc, "()V") == 0) return (void *)w_bq_clear;
    if (strcmp(name, "contains") == 0 && strcmp(desc, "(Ljava/lang/Object;)Z") == 0) return (void *)w_bq_contains;
  }
  if (strcmp(k->name, "java/awt/print/PrinterGraphicsImpl") == 0 &&
      strcmp(in, "java/awt/print/PrinterGraphics") == 0 &&
      strcmp(name, "getPrinterJob") == 0 &&
      strcmp(desc, "()Ljava/awt/print/PrinterJob;") == 0) {
    extern int64_t jc_awt_pg_get_printer_job(int64_t);
    return (void *)jc_awt_pg_get_printer_job;
  }
  if (strcmp(k->name, "java/awt/datatransfer/StringSelection") == 0 &&
      strcmp(in, "java/awt/datatransfer/Transferable") == 0) {
    extern int64_t jc_awt_iface_StringSelection_getTransferDataFlavors(int64_t);
    extern int64_t jc_awt_iface_StringSelection_isDataFlavorSupported(int64_t, int64_t);
    extern int64_t jc_awt_iface_StringSelection_getTransferData(int64_t, int64_t);
    if (strcmp(name, "getTransferDataFlavors") == 0) return (void *)jc_awt_iface_StringSelection_getTransferDataFlavors;
    if (strcmp(name, "isDataFlavorSupported") == 0) return (void *)jc_awt_iface_StringSelection_isDataFlavorSupported;
    if (strcmp(name, "getTransferData") == 0) return (void *)jc_awt_iface_StringSelection_getTransferData;
  }
  if (strcmp(k->name, "java/awt/datatransfer/SystemFlavorMap") == 0) {
    extern int64_t jc_awt_iface_SystemFlavorMap_getNativesForFlavors(int64_t, int64_t);
    extern int64_t jc_awt_iface_SystemFlavorMap_getFlavorsForNatives(int64_t, int64_t);
    extern int64_t jc_awt_iface_SystemFlavorMap_getNativesForFlavor(int64_t, int64_t);
    extern int64_t jc_awt_iface_SystemFlavorMap_getFlavorsForNative(int64_t, int64_t);
    if ((strcmp(in, "java/awt/datatransfer/FlavorMap") == 0 || strcmp(in, "java/awt/datatransfer/FlavorTable") == 0)) {
      if (strcmp(name, "getNativesForFlavors") == 0) return (void *)jc_awt_iface_SystemFlavorMap_getNativesForFlavors;
      if (strcmp(name, "getFlavorsForNatives") == 0) return (void *)jc_awt_iface_SystemFlavorMap_getFlavorsForNatives;
      if (strcmp(name, "getNativesForFlavor") == 0) return (void *)jc_awt_iface_SystemFlavorMap_getNativesForFlavor;
      if (strcmp(name, "getFlavorsForNative") == 0) return (void *)jc_awt_iface_SystemFlavorMap_getFlavorsForNative;
    }
  }
  if (strcmp(k->name, "java/awt/dnd/DragSourceContext") == 0) {
    extern void jc_awt_iface_DragSourceContext_dragEnter(int64_t, int64_t);
    extern void jc_awt_iface_DragSourceContext_dragOver(int64_t, int64_t);
    extern void jc_awt_iface_DragSourceContext_dropActionChanged(int64_t, int64_t);
    extern void jc_awt_iface_DragSourceContext_dragExit(int64_t, int64_t);
    extern void jc_awt_iface_DragSourceContext_dragDropEnd(int64_t, int64_t);
    extern void jc_awt_iface_DragSourceContext_dragMouseMoved(int64_t, int64_t);
    if (strcmp(in, "java/awt/dnd/DragSourceListener") == 0) {
      if (strcmp(name, "dragEnter") == 0) return (void *)jc_awt_iface_DragSourceContext_dragEnter;
      if (strcmp(name, "dragOver") == 0) return (void *)jc_awt_iface_DragSourceContext_dragOver;
      if (strcmp(name, "dropActionChanged") == 0) return (void *)jc_awt_iface_DragSourceContext_dropActionChanged;
      if (strcmp(name, "dragExit") == 0) return (void *)jc_awt_iface_DragSourceContext_dragExit;
      if (strcmp(name, "dragDropEnd") == 0) return (void *)jc_awt_iface_DragSourceContext_dragDropEnd;
    }
    if (strcmp(in, "java/awt/dnd/DragSourceMotionListener") == 0 && strcmp(name, "dragMouseMoved") == 0)
      return (void *)jc_awt_iface_DragSourceContext_dragMouseMoved;
  }
  if (strcmp(k->name, "java/awt/dnd/DropTarget") == 0 &&
      strcmp(in, "java/awt/dnd/DropTargetListener") == 0) {
    extern void jc_awt_iface_DropTarget_dragEnter(int64_t, int64_t);
    extern void jc_awt_iface_DropTarget_dragOver(int64_t, int64_t);
    extern void jc_awt_iface_DropTarget_dropActionChanged(int64_t, int64_t);
    extern void jc_awt_iface_DropTarget_dragExit(int64_t, int64_t);
    extern void jc_awt_iface_DropTarget_drop(int64_t, int64_t);
    if (strcmp(name, "dragEnter") == 0) return (void *)jc_awt_iface_DropTarget_dragEnter;
    if (strcmp(name, "dragOver") == 0) return (void *)jc_awt_iface_DropTarget_dragOver;
    if (strcmp(name, "dropActionChanged") == 0) return (void *)jc_awt_iface_DropTarget_dropActionChanged;
    if (strcmp(name, "dragExit") == 0) return (void *)jc_awt_iface_DropTarget_dragExit;
    if (strcmp(name, "drop") == 0) return (void *)jc_awt_iface_DropTarget_drop;
  }
  if (strcmp(k->name, "jc/MapMultiSink") == 0) {
    if (strcmp(in, "java/util/function/Consumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_mmsink_accept_obj;
    if (strcmp(in, "java/util/function/IntConsumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_mmsink_accept_int;
    if (strcmp(in, "java/util/function/LongConsumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_mmsink_accept_long;
    if (strcmp(in, "java/util/function/DoubleConsumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_mmsink_accept_double;
  }
  if (strcmp(k->name, "jc/SpliteratorSink") == 0) {
    if (strcmp(in, "java/util/function/Consumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_spliterator_sink_accept_obj;
    if (strcmp(in, "java/util/function/IntConsumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_spliterator_sink_accept_int;
    if (strcmp(in, "java/util/function/LongConsumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_spliterator_sink_accept_long;
    if (strcmp(in, "java/util/function/DoubleConsumer") == 0 && strcmp(name, "accept") == 0)
      return (void *)jc_spliterator_sink_accept_double;
  }
  if (strcmp(k->name, "jc/SpliteratorIterator") == 0) {
    if (strcmp(name, "hasNext") == 0) return (void *)w_iter_hasNext;
    if (strcmp(name, "remove") == 0) return (void *)w_iter_remove;
    if (strcmp(name, "next") == 0) return (void *)w_iter_next;
    if (strcmp(in, "java/util/PrimitiveIterator$OfInt") == 0 && strcmp(name, "nextInt") == 0)
      return (void *)jc_primiter_nextInt;
    if (strcmp(in, "java/util/PrimitiveIterator$OfLong") == 0 && strcmp(name, "nextLong") == 0)
      return (void *)jc_primiter_nextLong;
    if (strcmp(in, "java/util/PrimitiveIterator$OfDouble") == 0 && strcmp(name, "nextDouble") == 0)
      return (void *)jc_primiter_nextDouble;
  }
  return NULL;
}

void *jc_itab_lookup_opt(jc_class *k, jc_class *iface, const char *name, const char *desc) {
  int32_t has_dynamic = 0;
  for (jc_class *c = k; c; c = c->super) {
    if (jc_dynamic_is_class(c)) has_dynamic = 1;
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
  if (has_dynamic) {
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(k, name, desc, 1, 0, &info) && info.fn != NULL)
      return info.fn;
    void *dfn = jc_dynamic_default_method(k, iface, name, desc);
    if (dfn != NULL) return dfn;
  }
  void *bfn = builtin_iface_lookup(k, iface, name, desc);
  if (bfn) return bfn;
  /* Classes extending runtime builtin classes can inherit interface methods
   * without a compiled override; bridge the common ones here. */
  if (runtime_is_subclass(k, "java/util/concurrent/atomic/LongAdder")) {
    if (strcmp(name, "add") == 0 && strcmp(desc, "(J)V") == 0) return (void *)jc_longadder_add;
    if (strcmp(name, "increment") == 0 && strcmp(desc, "()V") == 0) return (void *)jc_longadder_increment;
    if (strcmp(name, "decrement") == 0 && strcmp(desc, "()V") == 0) return (void *)jc_longadder_decrement;
    if ((strcmp(name, "value") == 0 || strcmp(name, "sum") == 0 || strcmp(name, "longValue") == 0) &&
        strcmp(desc, "()J") == 0) return (void *)jc_longadder_sum;
  }
  /* java.util.AbstractQueue defines add/remove/element in terms of
   * offer/poll/peek. Classes that only implement the abstract methods have no
   * emitted entry for those inherited helpers, so resolve them here. */
  if (strcmp(name, "add") == 0 && strcmp(desc, "(Ljava/lang/Object;)Z") == 0)
    return jc_itab_lookup_opt(k, iface, "offer", desc);
  if (strcmp(name, "remove") == 0 && strcmp(desc, "()Ljava/lang/Object;") == 0)
    return jc_itab_lookup_opt(k, iface, "poll", desc);
  if (strcmp(name, "element") == 0 && strcmp(desc, "()Ljava/lang/Object;") == 0)
    return jc_itab_lookup_opt(k, iface, "peek", desc);
  return NULL;
}

/* Resolve only compiled/synthetic class implementations (and runtime-defined
 * dynamic classes), without falling back to builtin runtime dispatch. Used by
 * interface calls that also have a runtime intrinsic: compiled overrides must
 * win, while native runtime objects use the intrinsic implementation. */
void *jc_itab_lookup_compiled(jc_class *k, jc_class *iface, const char *name, const char *desc) {
  int32_t has_dynamic = 0;
  for (jc_class *c = k; c; c = c->super) {
    if (jc_dynamic_is_class(c)) has_dynamic = 1;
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
  if (has_dynamic) {
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(k, name, desc, 1, 0, &info) && info.fn != NULL)
      return info.fn;
    void *dfn = jc_dynamic_default_method(k, iface, name, desc);
    if (dfn != NULL) return dfn;
  }
  return NULL;
}

void *jc_virtual_lookup_compiled(jc_class *k, const char *name, const char *desc) {
  if (k == NULL || name == NULL || desc == NULL) return NULL;
  jc_reflect_method_info info;
  if (jc_reflect_lookup_method(k, name, desc, 1, 0, &info) && info.fn != NULL)
    return info.fn;
  return NULL;
}

void *jc_itab_lookup(jc_class *k, jc_class *iface, const char *name, const char *desc) {
  void *fn = jc_itab_lookup_opt(k, iface, name, desc);
  if (fn) return fn;
  fprintf(stderr, "jc: no interface implementation of %s.%s%s on %s\n", iface->name, name, desc, k ? k->name : "(null)");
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
  if (abs == 4.9406564584124654e-324) {
    snprintf(out, n, neg ? "-4.9E-324" : "4.9E-324");
    return;
  }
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
  if (b->len <= 1) return;
  uint16_t *out = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(b->len + 1));
  int32_t n = 0;
  for (int32_t i = b->len - 1; i >= 0; i--) {
    uint16_t c = b->data[i];
    if (c >= 0xDC00 && c <= 0xDFFF && i > 0 &&
        b->data[i - 1] >= 0xD800 && b->data[i - 1] <= 0xDBFF) {
      out[n++] = b->data[i - 1];
      out[n++] = c;
      i--;
    } else {
      out[n++] = c;
    }
  }
  out[n] = 0;
  memcpy(b->data, out, sizeof(uint16_t) * (size_t)n);
  b->len = n;
  b->data[b->len] = 0;
}

int64_t jc_sb_to_string(int64_t sb) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  jc_string *s = (jc_string *)jc_gc_alloc(sizeof(jc_string));
  s->klass = g_string;
  s->length = b->len;
  s->hash = 0;
  s->chars = (uint16_t *)jc_gc_alloc(sizeof(uint16_t) * (size_t)(b->len + 1));
  if (b->len) memcpy(s->chars, b->data, sizeof(uint16_t) * (size_t)b->len);
  s->chars[b->len] = 0;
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
	if (i < 0 || i >= str->length) jc_throw_sioobe_index(i, str->length);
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
	if (begin < 0 || end > str->length || begin > end) jc_throw_sioobe_range(begin, end, str->length);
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
  if (ch < 0 || ch > 0x10FFFF) return -1;
  if (from < 0) from = 0;
  if (ch >= 0x10000) {
    uint16_t hi = (uint16_t)(0xD800 + ((ch - 0x10000) >> 10));
    uint16_t lo = (uint16_t)(0xDC00 + ((ch - 0x10000) & 0x3FF));
    for (int32_t i = from; i + 1 < str->length; i++) {
      if (str->chars[i] == hi && str->chars[i + 1] == lo) return i;
    }
    return -1;
  }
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
  if (target == 0 || repl == 0) jc_throw_null();
  jc_class *kt = jc_class_of(target);
  if (kt == NULL || strcmp(kt->name, "java/lang/String") != 0) target = jc_obj_toString(target);
  jc_class *kr = jc_class_of(repl);
  if (kr == NULL || strcmp(kr->name, "java/lang/String") != 0) repl = jc_obj_toString(repl);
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

/* ----------------------------------------------------------- readers */

static int64_t new_list_obj(void);
int64_t jc_stream_new(int64_t list, int32_t is_int);

enum {
  JC_RK_STRING = 0,
  JC_RK_FILE = 1,
  JC_RK_STREAM = 2,
  JC_RK_BUFFER = 3,
  JC_RK_FILTER = 4,
  JC_RK_PUSHBACK = 5,
  JC_RK_PIPE = 6
};

enum {
  JC_WK_STRING = 0,
  JC_WK_FILE = 1,
  JC_WK_WRITER = 2,
  JC_WK_STREAM = 3,
  JC_WK_PIPE = 4
};

typedef struct jc_charpipe {
  uint16_t *buf;
  int32_t cap;
  int32_t head;
  int32_t count;
  int32_t writer_closed;
  int32_t reader_closed;
  int64_t reader_obj;
  int64_t writer_obj;
  pthread_mutex_t mu;
  pthread_cond_t not_empty;
  pthread_cond_t not_full;
} jc_charpipe;

static void throw_io2(const char *msg) {
  jc_class *k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void throw_illegal_arg2(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int reader_class_is(int64_t o, const char *name) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, name) == 0;
}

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
    } else {
      bytes[k++] = (char)(0xE0 | (c >> 12));
      bytes[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      bytes[k++] = (char)(0x80 | (c & 0x3F));
    }
  }
  int64_t out = jc_string_from_utf8(bytes, (int32_t)k);
  free(bytes);
  return out;
}

/* Decode one code unit from a stream-backed reader using its charset. */
typedef struct { jc_reader *r; } reader_get_ctx;
static int reader_get_file_byte(void *ctx) {
  jc_reader *r = ((reader_get_ctx *)ctx)->r;
  FILE *fp = (FILE *)r->fp;
  jc_io_wait_file(fp);
  return fgetc(fp);
}
static int reader_get_stream_byte(void *ctx) {
  jc_reader *r = ((reader_get_ctx *)ctx)->r;
  uint8_t b;
  if (jc_stream_read_bytes(r->inner, &b, 1) <= 0) return -1;
  return b;
}
static int32_t read_utf8_char(jc_reader *r) {
  reader_get_ctx ctx;
  ctx.r = r;
  void *info = r->cs != NULL ? r->cs : jc_charset_default_info();
  return jc_charset_read_char(info, reader_get_file_byte, &ctx,
                              &r->pending, &r->bomState);
}
static int32_t read_utf8_stream(jc_reader *r) {
  reader_get_ctx ctx;
  ctx.r = r;
  void *info = r->cs != NULL ? r->cs : jc_charset_default_info();
  return jc_charset_read_char(info, reader_get_stream_byte, &ctx,
                              &r->pending, &r->bomState);
}

/* --------------------------- character pipes */

static void charpipe_fail(jc_charpipe *p, const char *msg) {
  pthread_mutex_unlock(&p->mu);
  throw_io2(msg);
}

static jc_charpipe *new_charpipe(int32_t cap) {
  if (cap <= 0) throw_illegal_arg2("Pipe size <= 0");
  jc_charpipe *p = (jc_charpipe *)GC_MALLOC(sizeof(jc_charpipe));
  memset(p, 0, sizeof *p);
  p->cap = cap;
  p->buf = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
  pthread_mutex_init(&p->mu, NULL);
  pthread_cond_init(&p->not_empty, NULL);
  pthread_cond_init(&p->not_full, NULL);
  return p;
}

static int32_t charpipe_read1(jc_charpipe *p) {
  if (p == NULL) throw_io2("Pipe not connected");
  pthread_mutex_lock(&p->mu);
  for (;;) {
    if (p->writer_obj == 0) {
      pthread_mutex_unlock(&p->mu);
      throw_io2("Pipe not connected");
    }
    if (p->reader_closed) {
      pthread_mutex_unlock(&p->mu);
      throw_io2("Pipe closed");
    }
    if (p->count > 0) break;
    if (p->writer_closed) {
      pthread_mutex_unlock(&p->mu);
      return -1;
    }
    jc_cond_wait(&p->not_empty, &p->mu);
  }
  uint16_t ch = p->buf[p->head];
  p->head = (p->head + 1) % p->cap;
  p->count--;
  jc_cond_signal(&p->not_full);
  pthread_mutex_unlock(&p->mu);
  return ch;
}

static int32_t charpipe_read_arr(jc_charpipe *p, uint16_t *dst, int32_t len) {
  if (len <= 0) return 0;
  if (p == NULL) throw_io2("Pipe not connected");
  pthread_mutex_lock(&p->mu);
  for (;;) {
    if (p->writer_obj == 0) {
      pthread_mutex_unlock(&p->mu);
      throw_io2("Pipe not connected");
    }
    if (p->reader_closed) {
      pthread_mutex_unlock(&p->mu);
      throw_io2("Pipe closed");
    }
    if (p->count > 0) break;
    if (p->writer_closed) {
      pthread_mutex_unlock(&p->mu);
      return -1;
    }
    jc_cond_wait(&p->not_empty, &p->mu);
  }
  int32_t n = 0;
  while (n < len && p->count > 0) {
    dst[n++] = p->buf[p->head];
    p->head = (p->head + 1) % p->cap;
    p->count--;
  }
  jc_cond_broadcast(&p->not_full);
  pthread_mutex_unlock(&p->mu);
  return n;
}

static void charpipe_write(jc_charpipe *p, const uint16_t *data, int32_t len) {
  if (len <= 0) return;
  pthread_mutex_lock(&p->mu);
  if (p->writer_obj == 0) {
    pthread_mutex_unlock(&p->mu);
    throw_io2("Pipe not connected");
  }
  int32_t done = 0;
  while (done < len) {
    if (p->writer_closed || p->reader_closed) charpipe_fail(p, "Pipe closed");
    while (p->count == p->cap) {
      if (p->writer_closed || p->reader_closed) charpipe_fail(p, "Pipe closed");
      jc_cond_wait(&p->not_full, &p->mu);
    }
    int32_t tail = (p->head + p->count) % p->cap;
    while (done < len && p->count < p->cap) {
      p->buf[tail] = data[done++];
      tail = (tail + 1) % p->cap;
      p->count++;
    }
    jc_cond_broadcast(&p->not_empty);
  }
  pthread_mutex_unlock(&p->mu);
}

static int32_t charpipe_available(jc_charpipe *p) {
  pthread_mutex_lock(&p->mu);
  int32_t n = p->count;
  pthread_mutex_unlock(&p->mu);
  return n;
}

static void charpipe_close_writer(jc_charpipe *p) {
  if (p == NULL) return;
  pthread_mutex_lock(&p->mu);
  p->writer_closed = 1;
  jc_cond_broadcast(&p->not_empty);
  jc_cond_broadcast(&p->not_full);
  pthread_mutex_unlock(&p->mu);
}

static void charpipe_close_reader(jc_charpipe *p) {
  if (p == NULL) return;
  pthread_mutex_lock(&p->mu);
  p->reader_closed = 1;
  p->head = 0;
  p->count = 0;
  jc_cond_broadcast(&p->not_empty);
  jc_cond_broadcast(&p->not_full);
  pthread_mutex_unlock(&p->mu);
}

/* --------------------------- reader dispatch */

static int32_t reader_underlying(int64_t o, jc_reader *r) {
  if (r->kind == JC_RK_STRING) {
    if (r->pos >= r->s->length) return -1;
    return r->s->chars[r->pos++];
  }
  if (r->kind == JC_RK_FILE) {
    if (r->fp == NULL) return -1;
    return read_utf8_char(r);
  }
  if (r->kind == JC_RK_STREAM) return read_utf8_stream(r);
  if (r->kind == JC_RK_BUFFER || r->kind == JC_RK_FILTER) return jc_reader_read1(r->inner);
  if (r->kind == JC_RK_PUSHBACK) {
    if (r->pbpos < r->pbcap) return r->pb[r->pbpos++];
    return jc_reader_read1(r->inner);
  }
  if (r->kind == JC_RK_PIPE) return charpipe_read1((jc_charpipe *)r->pipe);
  return -1;
}

static int32_t reader_take_char(int64_t o, jc_reader *r) {
  if (r->peekSet) {
    int32_t c = r->peekChar;
    r->peekSet = 0;
    return c;
  }
  if (r->kind == JC_RK_BUFFER && r->marking) {
    if (r->markpos < r->marklen) return r->markbuf[r->markpos++];
    int32_t c = reader_underlying(o, r);
    if (c < 0) return c;
    if (r->marklen == r->markcap) {
      int32_t cap = r->markcap ? r->markcap * 2 : 64;
      uint16_t *grown = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
      if (r->marklen > 0) memcpy(grown, r->markbuf, sizeof(uint16_t) * (size_t)r->marklen);
      r->markbuf = grown;
      r->markcap = cap;
    }
    r->markbuf[r->marklen++] = (uint16_t)c;
    if (r->marklen > r->marklimit) {
      r->marking = 0;
      r->marklen = 0;
      r->markpos = 0;
    } else {
      r->markpos = r->marklen;
    }
    return c;
  }
  return reader_underlying(o, r);
}

static int32_t reader_peek_char(int64_t o, jc_reader *r) {
  if (!r->peekSet) {
    r->peekChar = reader_take_char(o, r);
    r->peekSet = 1;
  }
  return r->peekChar;
}

static int32_t reader_apply_line(jc_reader *r, int32_t c) {
  if (!r->isLine) return c;
  if (c < 0) {
    if (r->linePending) {
      r->lineNumber++;
      r->linePending = 0;
    }
    return c;
  }
  if (r->skipLF) {
    r->skipLF = 0;
    if (c == '\n') {
      r->linePending = 0;
      return c;
    }
  }
  if (c == '\r') {
    r->lineNumber++;
    r->skipLF = 1;
    r->linePending = 0;
  } else if (c == '\n') {
    r->lineNumber++;
    r->linePending = 0;
  } else {
    r->linePending = 1;
  }
  return c;
}

void jc_reader_init(int64_t o, int64_t s) {
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_STRING;
  r->s = as_str(s);
  r->pos = 0;
  r->mark = 0;
  r->cs = jc_charset_default_info();
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_open_file_cs(int64_t o, int64_t path, int64_t cs) {
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_FILE;
  r->fp = jc_open_file_for_read(path);
  r->cs = jc_charset_info_from_obj(cs);
  if (r->cs == NULL) r->cs = jc_charset_default_info();
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_open_file(int64_t o, int64_t path) {
  jc_reader_open_file_cs(o, path, 0);
}

void jc_reader_wrap_stream_cs(int64_t o, int64_t inner, int64_t cs) {
  if (inner == 0) jc_throw_null();
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_STREAM;
  r->inner = inner;
  r->cs = jc_charset_info_from_obj(cs);
  if (r->cs == NULL) r->cs = jc_charset_default_info();
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_wrap_stream(int64_t o, int64_t inner) {
  jc_reader_wrap_stream_cs(o, inner, 0);
}

void jc_reader_wrap_stream_name(int64_t o, int64_t inner, int64_t name) {
  int64_t cs = jc_charset_forName_io(name);
  jc_reader_wrap_stream_cs(o, inner, cs);
}

void jc_reader_wrap_stream_charset(int64_t o, int64_t inner, int64_t arg) {
  int64_t cs = arg;
  if (arg != 0) {
    jc_class *k = jc_class_of(arg);
    if (k != NULL && strcmp(k->name, "java/lang/String") == 0) {
      cs = jc_charset_forName_io(arg);
    }
  }
  jc_reader_wrap_stream_cs(o, inner, cs);
}

void jc_reader_wrap(int64_t o, int64_t inner) {
  jc_reader_wrap_size(o, inner, 0);
}

void jc_reader_wrap_size(int64_t o, int64_t inner, int32_t size) {
  (void)size;
  if (inner == 0) jc_throw_null();
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_BUFFER;
  r->inner = inner;
  if (reader_class_is(o, "java/io/LineNumberReader")) r->isLine = 1;
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_filter_reader_init(int64_t o, int64_t inner) {
  if (inner == 0) jc_throw_null();
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_FILTER;
  r->inner = inner;
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_pushback_reader_init(int64_t o, int64_t inner, int32_t size) {
  if (inner == 0) jc_throw_null();
  if (size <= 0) throw_illegal_arg2("size <= 0");
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_PUSHBACK;
  r->inner = inner;
  r->pbcap = size;
  r->pbpos = size;
  r->pb = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)size);
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_pushback_reader_unread1(int64_t o, int32_t c) {
  jc_reader *r = reader_of(o);
  if (c < 0) throw_io2("negative character");
  if (r->pbpos == 0) throw_io2("Pushback buffer is full");
  r->pb[--r->pbpos] = (uint16_t)c;
}

void jc_pushback_reader_unread_chars(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_reader *r = reader_of(o);
  if (len > r->pbpos) throw_io2("Pushback buffer is full");
  r->pbpos -= len;
  memcpy(r->pb + r->pbpos, (uint16_t *)a->data + off, sizeof(uint16_t) * (size_t)len);
}

void jc_line_reader_setLineNumber(int64_t o, int32_t n) {
  jc_reader *r = reader_of(o);
  r->lineNumber = n;
  r->markedLineNumber = n;
}

int32_t jc_line_reader_getLineNumber(int64_t o) { return reader_of(o)->lineNumber; }

void jc_piped_reader_init(int64_t o, int32_t pipeSize) {
  jc_charpipe *p = new_charpipe(pipeSize);
  p->reader_obj = o;
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = JC_RK_PIPE;
  r->pipe = p;
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_piped_reader_connect(int64_t o, int64_t writer) {
  if (writer == 0) jc_throw_null();
  jc_reader *r = reader_of(o);
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)writer + 8);
  if (w == NULL) jc_throw_null();
  jc_charpipe *p = (jc_charpipe *)r->pipe;
  if (p == NULL) throw_io2("Pipe not connected");
  if (p->writer_obj != 0 || w->pipe != NULL) throw_io2("Already connected");
  if (p->reader_closed || w->closed) throw_io2("Pipe closed");
  w->pipe = p;
  p->writer_obj = writer;
}

void jc_piped_reader_init_writer(int64_t o, int64_t writer, int32_t pipeSize) {
  if (writer == 0) jc_throw_null();
  jc_piped_reader_init(o, pipeSize);
  jc_piped_reader_connect(o, writer);
}

int32_t jc_piped_reader_ready(int64_t o) {
  jc_reader *r = reader_of(o);
  if (r->kind != JC_RK_PIPE) return 0;
  jc_charpipe *p = (jc_charpipe *)r->pipe;
  if (p == NULL || p->writer_obj == 0) throw_io2("Pipe not connected");
  if (p->reader_closed) throw_io2("Pipe closed");
  return p->count > 0;
}

void jc_piped_writer_init(int64_t o) {
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = JC_WK_PIPE;
  w->pipe = NULL;
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_piped_writer_connect(int64_t o, int64_t reader) {
  if (reader == 0) jc_throw_null();
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  if (w == NULL) jc_throw_null();
  jc_reader *r = reader_of(reader);
  jc_charpipe *p = (jc_charpipe *)r->pipe;
  if (p == NULL) throw_io2("Pipe not connected");
  if (w->pipe != NULL || p->writer_obj != 0) throw_io2("Already connected");
  if (p->reader_closed || w->closed) throw_io2("Pipe closed");
  w->pipe = p;
  p->writer_obj = o;
}

void jc_piped_writer_init_reader(int64_t o, int64_t reader) {
  if (reader == 0) jc_throw_null();
  jc_piped_writer_init(o);
  jc_piped_writer_connect(o, reader);
}

void jc_reader_close(int64_t o) {
  if (o == 0) return;
  jc_reader *r = *(jc_reader **)((char *)(intptr_t)o + 8);
  if (r == NULL || r->closed) return;
  r->closed = 1;
  if (r->kind == JC_RK_FILE) {
    if (r->fp != NULL) fclose((FILE *)r->fp);
    r->fp = NULL;
  } else if (r->kind == JC_RK_STREAM) {
    if (r->inner) jc_is_close_virtual(r->inner);
  } else if (r->kind == JC_RK_BUFFER || r->kind == JC_RK_FILTER || r->kind == JC_RK_PUSHBACK) {
    if (r->inner) jc_reader_close_virtual(r->inner);
  } else if (r->kind == JC_RK_PIPE) {
    charpipe_close_reader((jc_charpipe *)r->pipe);
  }
}

void jc_reader_close_virtual(int64_t o) {
  if (o == 0) return;
  if (jc_reflect_call_close(o)) return;
  jc_reader_close(o);
}

int32_t jc_reader_read1(int64_t o) {
  jc_reader *r = reader_of(o);
  int32_t c = reader_take_char(o, r);
  return reader_apply_line(r, c);
}

int32_t jc_reader_read_arr_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_reader *r = reader_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len == 0) return 0;
  uint16_t *dst = (uint16_t *)a->data;
  if (r->kind == JC_RK_STRING && !r->peekSet && !r->isLine && !(r->kind == JC_RK_BUFFER && r->marking)) {
    int32_t avail = r->s->length - r->pos;
    int32_t n = avail < len ? avail : len;
    if (n <= 0) return -1;
    memcpy(dst + off, r->s->chars + r->pos, sizeof(uint16_t) * (size_t)n);
    r->pos += n;
    return n;
  }
  if (r->kind == JC_RK_PIPE && !r->peekSet) {
    int32_t n = charpipe_read_arr((jc_charpipe *)r->pipe, dst + off, len);
    return n;
  }
  int32_t n = 0;
  while (n < len) {
    int32_t c = jc_reader_read1(o);
    if (c < 0) break;
    dst[off + n++] = (uint16_t)c;
  }
  if (n == 0) return -1;
  return n;
}

int32_t jc_reader_read_arr(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return jc_reader_read_arr_range(o, arr, 0, ((jc_array *)(intptr_t)arr)->length);
}

int64_t jc_reader_skip(int64_t o, int64_t n) {
  if (n <= 0) return 0;
  int64_t done = 0;
  while (done < n) {
    int32_t c = jc_reader_read1(o);
    if (c < 0) break;
    done++;
  }
  return done;
}

int32_t jc_reader_ready(int64_t o) {
  jc_reader *r = reader_of(o);
  if (r->kind == JC_RK_STRING) return 1;
  if (r->kind == JC_RK_FILE) return r->fp != NULL;
  if (r->kind == JC_RK_STREAM) return jc_is_available(r->inner) > 0;
  if (r->kind == JC_RK_PIPE) return jc_piped_reader_ready(o);
  if (r->kind == JC_RK_PUSHBACK || r->kind == JC_RK_FILTER) {
    if (r->kind == JC_RK_PUSHBACK && r->pbpos < r->pbcap) return 1;
    return jc_reader_ready(r->inner);
  }
  if (r->kind == JC_RK_BUFFER) {
    if (r->peekSet) return 1;
    if (r->marking && r->markpos < r->marklen) return 1;
    return jc_reader_ready(r->inner);
  }
  return 0;
}

int32_t jc_reader_markSupported(int64_t o) {
  jc_reader *r = reader_of(o);
  if (r->kind == JC_RK_STRING || r->kind == JC_RK_BUFFER) return 1;
  if (r->kind == JC_RK_FILTER) return jc_reader_markSupported(r->inner);
  return 0;
}

void jc_reader_mark(int64_t o, int32_t readAhead) {
  jc_reader *r = reader_of(o);
  if (r->kind == JC_RK_STRING) {
    r->mark = r->pos;
    return;
  }
  if (r->kind == JC_RK_BUFFER) {
    r->marking = 1;
    r->marklen = 0;
    r->markpos = 0;
    r->marklimit = readAhead < 0 ? 0 : readAhead;
    r->markedLineNumber = r->lineNumber;
    return;
  }
  if (r->kind == JC_RK_FILTER) {
    jc_reader_mark(r->inner, readAhead);
    return;
  }
  if (r->kind == JC_RK_PUSHBACK) throw_io2("mark/reset not supported");
  /* Default Reader.mark is a no-op for unsupported readers. */
  (void)readAhead;
}

void jc_reader_reset(int64_t o) {
  jc_reader *r = reader_of(o);
  if (r->kind == JC_RK_STRING) {
    r->pos = r->mark;
    r->peekSet = 0;
    return;
  }
  if (r->kind == JC_RK_BUFFER) {
    if (!r->marking) throw_io2("Mark invalid");
    r->markpos = 0;
    if (r->isLine) r->lineNumber = r->markedLineNumber;
    r->skipLF = 0;
    r->linePending = 0;
    return;
  }
  if (r->kind == JC_RK_FILTER) {
    jc_reader_reset(r->inner);
    return;
  }
  throw_io2("mark/reset not supported");
}

int64_t jc_reader_readLine(int64_t o) {
  int32_t cap = 128, len = 0;
  uint16_t *buf = (uint16_t *)malloc(sizeof(uint16_t) * (size_t)cap);
  int32_t c = -1;
  for (;;) {
    c = jc_reader_read1(o);
    if (c < 0) break;
    if (c == '\n') break;
    if (c == '\r') {
      jc_reader *r = reader_of(o);
      int32_t p = reader_peek_char(o, r);
      if (p == '\n') (void)jc_reader_read1(o);
      break;
    }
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
  int64_t out = mkstr16(buf, len);
  free(buf);
  return out;
}

int64_t jc_reader_transferTo(int64_t o, int64_t writer) {
  if (writer == 0) jc_throw_null();
  jc_array *buf = (jc_array *)jc_newarray(jc_class_for_name("[C"), 8192, 2);
  int64_t total = 0;
  for (;;) {
    int32_t n = jc_reader_read_arr_range(o, (int64_t)(intptr_t)buf, 0, 8192);
    if (n <= 0) break;
    jc_writer_write_chars(writer, (int64_t)(intptr_t)buf, 0, n);
    total += n;
  }
  return total;
}

int64_t jc_reader_encoding(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  if (k != NULL && (strcmp(k->name, "java/io/OutputStreamWriter") == 0 ||
                    strcmp(k->name, "java/io/FileWriter") == 0)) {
    jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
    if (w == NULL || w->closed) return 0;
    if (w->cs != NULL) return jc_charset_info_name(w->cs);
  } else {
    jc_reader *r = *(jc_reader **)((char *)(intptr_t)o + 8);
    if (r == NULL || r->closed) return 0;
    if (r->cs != NULL) return jc_charset_info_name(r->cs);
  }
  return jc_string_from_utf8("UTF8", 4);
}

int64_t jc_reader_lines(int64_t o) {
  int64_t list = new_list_obj();
  for (;;) {
    int64_t line = jc_reader_readLine(o);
    if (line == 0) break;
    jc_list_add(list, line);
  }
  return jc_stream_new(list, 0);
}

int64_t jc_reader_null(void) {
  jc_class *k = jc_class_for_name("java/io/StringReader");
  if (k == NULL) k = jc_class_for_name("java/io/Reader");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_reader_init(o, jc_string_from_utf8("", 0));
  return o;
}

/* ----------------------------------------------------------- writers */

static jc_writer *writer_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  if (!w) jc_throw_null();
  return w;
}

static int writer_class_is(int64_t o, const char *name) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, name) == 0;
}

static void writer_flush_obj(int64_t o);

static void writer_write_utf16_obj(int64_t o, const uint16_t *chars, int32_t n) {
  jc_writer *w = writer_of(o);
  if (n <= 0) return;
  if (w->kind == JC_WK_STRING) {
    for (int32_t i = 0; i < n; i++) jc_sb_append_char(w->sb, chars[i]);
  } else if (w->kind == JC_WK_FILE) {
    void *info = w->cs != NULL ? w->cs : jc_charset_default_info();
    uint8_t *buf = NULL;
    int32_t k = 0;
    int32_t wb = jc_charset_needs_bom(info) && !w->bomState;
    jc_charset_encode_units_ex(info, chars, n, wb, &buf, &k);
    if (wb) w->bomState = 1;
    if (k > 0 && w->fp != NULL) {
      fwrite(buf, 1, (size_t)k, (FILE *)w->fp);
      fflush((FILE *)w->fp);
    }
    free(buf);
  } else if (w->kind == JC_WK_WRITER) {
    writer_write_utf16_obj(w->target, chars, n);
  } else if (w->kind == JC_WK_STREAM) {
    void *info = w->cs != NULL ? w->cs : jc_charset_default_info();
    uint8_t *buf = NULL;
    int32_t k = 0;
    int32_t wb = jc_charset_needs_bom(info) && !w->bomState;
    jc_charset_encode_units_ex(info, chars, n, wb, &buf, &k);
    if (wb) w->bomState = 1;
    if (k > 0) jc_out_write_bytes_any(w->target, buf, k);
    free(buf);
  } else if (w->kind == JC_WK_PIPE) {
    if (w->pipe == NULL) throw_io2("Pipe not connected");
    charpipe_write((jc_charpipe *)w->pipe, chars, n);
  }
  if (w->autoFlush) {
    int32_t nl = 0;
    for (int32_t i = 0; i < n; i++) {
      if (chars[i] == '\n') { nl = 1; break; }
    }
    if (nl) writer_flush_obj(o);
  }
}

static void writer_flush_obj(int64_t o) {
  jc_writer *w = writer_of(o);
  if (w->kind == JC_WK_FILE) {
    if (w->fp) fflush((FILE *)w->fp);
  } else if (w->kind == JC_WK_WRITER) {
    jc_writer_flush(w->target);
  } else if (w->kind == JC_WK_STREAM) {
    jc_os_flush(w->target);
  } else if (w->kind == JC_WK_PIPE && w->pipe != NULL) {
    jc_charpipe *p = (jc_charpipe *)w->pipe;
    if (p->reader_closed || w->closed) throw_io2("Pipe closed");
    pthread_mutex_lock(&p->mu);
    jc_cond_broadcast(&p->not_empty);
    pthread_mutex_unlock(&p->mu);
  }
}

void jc_writer_init(int64_t o) {
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = JC_WK_STRING;
  w->sb = jc_sb_new();
  w->cs = jc_charset_default_info();
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_file_init_cs(int64_t o, int64_t path, int64_t cs, int32_t append) {
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = JC_WK_FILE;
  w->fp = jc_open_file_for_write(path, append);
  w->owned = 1;
  w->cs = jc_charset_info_from_obj(cs);
  if (w->cs == NULL) w->cs = jc_charset_default_info();
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_file_init(int64_t o, int64_t path, int32_t append) {
  jc_writer_file_init_cs(o, path, 0, append);
}

void jc_writer_file_init_name(int64_t o, int64_t path, int32_t append, int64_t name) {
  int64_t cs = jc_charset_forName_io(name);
  jc_writer_file_init_cs(o, path, cs, append);
}

void jc_writer_wrap(int64_t o, int64_t inner) {
  jc_writer_wrap_flush(o, inner, 0);
}

void jc_writer_wrap_size(int64_t o, int64_t inner, int32_t size) {
  (void)size;
  jc_writer_wrap_flush(o, inner, 0);
}

void jc_writer_wrap_flush(int64_t o, int64_t inner, int32_t autoFlush) {
  if (inner == 0) jc_throw_null();
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = JC_WK_WRITER;
  w->target = inner;
  w->autoFlush = autoFlush;
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_write_str(int64_t o, int64_t s) {
  if (s == 0) {
    writer_write_utf16_obj(o, (const uint16_t *)u"null", 4);
    return;
  }
  jc_string *str = as_str(s);
  writer_write_utf16_obj(o, str->chars, str->length);
}

void jc_writer_write_char(int64_t o, int32_t c) {
  uint16_t ch = (uint16_t)c;
  writer_write_utf16_obj(o, &ch, 1);
}

void jc_writer_write_str_range(int64_t o, int64_t s, int32_t off, int32_t len) {
  jc_string *str = as_str(s);
  if (off < 0 || len < 0 || off + len > str->length) jc_throw_aioobe();
  writer_write_utf16_obj(o, str->chars + off, len);
}

void jc_writer_write_chars(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  writer_write_utf16_obj(o, (uint16_t *)a->data + off, len);
}

void jc_writer_write_bytes(int64_t o, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  jc_writer *w = writer_of(o);
  if (w->kind == JC_WK_FILE) {
    if (w->fp) { fwrite(p, 1, (size_t)n, (FILE *)w->fp); fflush((FILE *)w->fp); }
  } else if (w->kind == JC_WK_STREAM) {
    jc_out_write_bytes_any(w->target, p, n);
  } else if (w->kind == JC_WK_WRITER) {
    jc_out_write_bytes_any(w->target, p, n);
  } else if (w->kind == JC_WK_STRING) {
    for (int32_t i = 0; i < n; i++) jc_sb_append_char(w->sb, p[i]);
  }
}

void jc_writer_newLine(int64_t o) {
#ifdef _WIN32
  writer_write_utf16_obj(o, (const uint16_t *)u"\r\n", 2);
#else
  writer_write_utf16_obj(o, (const uint16_t *)u"\n", 1);
#endif
}

void jc_writer_append_seq(int64_t o, int64_t csq) {
  int64_t s = jc_obj_toString(csq);
  jc_writer_write_str(o, s);
}

void jc_writer_append_seq_range(int64_t o, int64_t csq, int32_t start, int32_t end) {
  int64_t s = jc_obj_toString(csq);
  if (s == 0) s = jc_string_from_utf8("null", 4);
  jc_string *str = as_str(s);
  if (start < 0 || end < start || end > str->length) jc_throw_aioobe();
  writer_write_utf16_obj(o, str->chars + start, end - start);
}

void jc_writer_append_char(int64_t o, int32_t c) { jc_writer_write_char(o, c); }

void jc_writer_flush(int64_t o) { writer_flush_obj(o); }

void jc_writer_flush_auto(int64_t o) {
  jc_writer *w = writer_of(o);
  if (w->autoFlush) writer_flush_obj(o);
}

void jc_writer_close(int64_t o) {
  if (o == 0) return;
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  if (w == NULL || w->closed) return;
  w->closed = 1;
  if (w->kind == JC_WK_FILE) {
    if (w->fp != NULL && w->owned) fclose((FILE *)w->fp);
    w->fp = NULL;
  } else if (w->kind == JC_WK_WRITER) {
    if (w->target) jc_writer_close_virtual(w->target);
  } else if (w->kind == JC_WK_STREAM) {
    if (w->target) jc_is_close_virtual(w->target);
  } else if (w->kind == JC_WK_PIPE) {
    charpipe_close_writer((jc_charpipe *)w->pipe);
  }
}

void jc_writer_close_virtual(int64_t o) {
  if (o == 0) return;
  if (jc_reflect_call_close(o)) return;
  jc_writer_close(o);
}

int64_t jc_writer_to_string(int64_t o) {
  jc_writer *w = writer_of(o);
  if (w->kind == JC_WK_STRING) return jc_sb_to_string(w->sb);
  if (w->kind == JC_WK_WRITER) return jc_writer_to_string(w->target);
  return jc_string_from_utf8("", 0);
}

int64_t jc_stringwriter_getBuffer(int64_t o) {
  jc_writer *w = writer_of(o);
  jc_class *k = jc_class_for_name("java/lang/StringBuffer");
  if (k == NULL) k = jc_class_for_name("java/lang/StringBuilder");
  int64_t buf = (int64_t)(intptr_t)jc_alloc(k);
  if (w->kind == JC_WK_STRING && w->sb != 0) {
    /* Both StringBuilder and StringBuffer use the same jc_sb layout. */
    jc_sb *src = (jc_sb *)(intptr_t)w->sb;
    jc_sb *dst = (jc_sb *)(intptr_t)buf;
    dst->len = src->len;
    dst->cap = src->cap;
    dst->data = src->data;
  }
  return buf;
}

/* ----------------------------------------------------------- iterators */

enum {
  JC_WRAP_NONE = 0,
  JC_WRAP_UNMOD_LIST,
  JC_WRAP_SYNC_LIST,
  JC_WRAP_UNMOD_SET,
  JC_WRAP_SYNC_SET,
  JC_WRAP_UNMOD_MAP,
  JC_WRAP_SYNC_MAP,
  JC_WRAP_UNMOD_COLL,
  JC_WRAP_SYNC_COLL
};

static int32_t wrapper_kind(int64_t o) {
  if (o == 0) return JC_WRAP_NONE;
  jc_class *k = jc_class_of(o);
  if (k == NULL) return JC_WRAP_NONE;
  const char *n = k->name;
  if (strncmp(n, "java/util/Collections$", 22) != 0) return JC_WRAP_NONE;
  const char *s = n + 22;
  int32_t sync = strncmp(s, "Synchronized", 12) == 0;
  int32_t unmod = strncmp(s, "Unmodifiable", 12) == 0;
  if (!sync && !unmod) return JC_WRAP_NONE;
  if (strstr(s, "Map") != NULL) return sync ? JC_WRAP_SYNC_MAP : JC_WRAP_UNMOD_MAP;
  if (strstr(s, "List") != NULL) return sync ? JC_WRAP_SYNC_LIST : JC_WRAP_UNMOD_LIST;
  if (strstr(s, "Set") != NULL) return sync ? JC_WRAP_SYNC_SET : JC_WRAP_UNMOD_SET;
  return sync ? JC_WRAP_SYNC_COLL : JC_WRAP_UNMOD_COLL;
}

static int32_t wrapper_is_unmod(int32_t wk) {
  return wk == JC_WRAP_UNMOD_LIST || wk == JC_WRAP_UNMOD_SET ||
         wk == JC_WRAP_UNMOD_MAP || wk == JC_WRAP_UNMOD_COLL;
}

static int64_t wrapper_target_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static void unmod_throw(void) {
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "unmodifiable collection");
}

static int64_t wrapper_mutex(int64_t o);

/* wrapper_enter returns 1 when it acquired the synchronized wrapper monitor;
 * the caller must jc_monitor_exit(o) after the delegated call. It throws for
 * mutating operations on unmodifiable views. */
static int32_t wrapper_enter(int64_t o, int32_t mutating, int64_t *target) {
  int32_t wk = wrapper_kind(o);
  if (wk == JC_WRAP_NONE) {
    *target = o;
    return 0;
  }
  if (wrapper_is_unmod(wk)) {
    if (mutating) unmod_throw();
    *target = wrapper_target_of(o);
    return 0;
  }
  jc_monitor_enter(wrapper_mutex(o));
  *target = wrapper_target_of(o);
  return 1;
}

static int64_t wrapper_new(const char *cls, int64_t target) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/util/Collections$UnmodifiableCollection");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = target;
  *(int64_t *)((char *)o + 16) = 0;
  return (int64_t)(intptr_t)o;
}

static int64_t wrapper_new_mutex(const char *cls, int64_t target, int64_t mutex) {
  int64_t o = wrapper_new(cls, target);
  *(int64_t *)((char *)(intptr_t)o + 16) = mutex;
  return o;
}

static int64_t wrapper_mutex(int64_t o) {
  int64_t mutex = *(int64_t *)((char *)(intptr_t)o + 16);
  return mutex != 0 ? mutex : o;
}

static int64_t wrapper_new_like(int64_t orig, int64_t target) {
  int32_t wk = wrapper_kind(orig);
  if (wk == JC_WRAP_NONE) return target;
  const char *cls = jc_class_of(orig)->name;
  if (wk == JC_WRAP_SYNC_MAP || wk == JC_WRAP_SYNC_SET ||
      wk == JC_WRAP_SYNC_LIST || wk == JC_WRAP_SYNC_COLL) {
    return wrapper_new_mutex(cls, target, wrapper_mutex(orig));
  }
  return wrapper_new(cls, target);
}

static void wrapper_exit(int64_t o) {
  jc_monitor_exit(wrapper_mutex(o));
}

typedef struct jc_iter {
  int32_t kind; /* 0 = list, 1 = map keys, 2 = map entries, 3 = list reverse, 4 = spliterator */
  int32_t idx;
  int64_t owner;
  int32_t unmod;
  int32_t canRemove;
  int32_t last;
  int32_t iter_kind;
  int32_t hasCache;
  int32_t _pad;
  int64_t lastKey;
  int64_t guard;
  int64_t cache;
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
  memset(it, 0, sizeof *it);
  it->kind = kind;
  it->idx = 0;
  it->owner = owner;
  it->last = -1;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

static int64_t list_iter_new(int64_t l, int32_t kind) {
  int64_t out = iter_new("java/util/Iterator", kind, l);
  jc_iter *it = *(jc_iter **)((char *)(intptr_t)out + 8);
  if (wrapper_is_unmod(wrapper_kind(l))) it->unmod = 1;
  if (kind == 3) it->idx = jc_coll_size(l) - 1;
  return out;
}

int64_t jc_list_iterator(int64_t l) {
  if (is_cow_list_obj(l)) return jc_cow_list_iterator(l);
  return list_iter_new(l, 0);
}

int64_t jc_list_descending_iterator(int64_t l) {
  if (is_cow_list_obj(l)) return jc_cow_list_iterator(l);
  return list_iter_new(l, 3);
}

typedef struct JcEntry {
  int64_t map;
  int64_t key;
  int64_t value;
} JcEntry;

static JcEntry *entry_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(JcEntry **)((char *)(intptr_t)o + 8);
}

static int64_t make_entry_guard(int64_t map, int32_t idx, int64_t guard) {
  jc_map *m = (jc_map *)(intptr_t)map;
  JcEntry *e = (JcEntry *)GC_MALLOC(sizeof(JcEntry));
  e->map = guard != 0 ? guard : map;
  e->key = m->keys[idx];
  e->value = m->vals[idx];
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Map$Entry"));
  *(JcEntry **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

static int64_t make_entry(int64_t map, int32_t idx) {
  return make_entry_guard(map, idx, 0);
}

int64_t jc_map_entry_new(int64_t map, int64_t k, int64_t v) {
  JcEntry *e = (JcEntry *)GC_MALLOC(sizeof(JcEntry));
  e->map = map;
  e->key = k;
  e->value = v;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Map$Entry"));
  *(JcEntry **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

static int64_t map_view_set(int64_t m, int32_t kind);

int64_t jc_map_entrySet(int64_t m) {
  if (is_skipmap_obj(m)) return jc_skipmap_entrySet(m);
  int32_t wk = wrapper_kind(m);
  if (wk == JC_WRAP_UNMOD_MAP || wk == JC_WRAP_SYNC_MAP) {
    int64_t inner = jc_map_entrySet(wrapper_target_of(m));
    jc_iter *innerIt = *(jc_iter **)((char *)(intptr_t)inner + 8);
    if (innerIt != NULL) innerIt->guard = m;
    if (wk == JC_WRAP_UNMOD_MAP) {
      return wrapper_new("java/util/Collections$UnmodifiableSet", inner);
    }
    return wrapper_new_mutex("java/util/Collections$SynchronizedSet", inner, wrapper_mutex(m));
  }
  return map_view_set(m, 2);
}

static int64_t map_view_set(int64_t m, int32_t kind) {
  jc_class *k = jc_class_for_name("java/util/Set");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = kind;
  it->idx = 0;
  it->owner = m;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

static int64_t w_entry_getKey(int64_t o) { return entry_of(o)->key; }
static int64_t w_entry_getValue(int64_t o) { return entry_of(o)->value; }
static int64_t w_entry_setValue(int64_t o, int64_t v) {
  JcEntry *e = entry_of(o);
  if (e->map == -1) unmod_throw();
  int64_t old = e->value;
  if (e->map != 0) {
    jc_class *mk = jc_class_of(e->map);
    if (mk != NULL && strcmp(mk->name, "java/util/concurrent/ConcurrentHashMap") == 0)
      jc_chm_put(e->map, e->key, v);
    else
      jc_map_put(e->map, e->key, v);
  }
  e->value = v;
  return old;
}

int64_t jc_map_keySet(int64_t m) {
  if (is_skipmap_obj(m)) return jc_skipmap_keySet(m);
  int32_t wk = wrapper_kind(m);
  if (wk == JC_WRAP_UNMOD_MAP || wk == JC_WRAP_SYNC_MAP) {
    int64_t inner = jc_map_keySet(wrapper_target_of(m));
    if (wk == JC_WRAP_UNMOD_MAP) {
      return wrapper_new("java/util/Collections$UnmodifiableSet", inner);
    }
    return wrapper_new_mutex("java/util/Collections$SynchronizedSet", inner, wrapper_mutex(m));
  }
  return map_view_set(m, 1);
}

int64_t jc_collections_newSetFromMap(int64_t m) {
  if (m == 0) jc_throw_null();
  return jc_map_keySet(m);
}

int32_t jc_set_add(int64_t s, int64_t v) {
  if (is_cow_set_obj(s)) return jc_cow_set_add(s, v);
  if (is_skipset_obj(s)) return jc_skipset_add(s, v);
  if (is_treeset_obj(s)) return jc_treeset_add(s, v);
  int64_t target; int32_t locked = wrapper_enter(s, 1, &target);
  int32_t r;
  if (target != s) {
    r = jc_set_add(target, v);
  } else {
    if (s == 0) jc_throw_null();
    jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
    if (set == NULL || set->kind != 1) { r = 0; }
    else {
      int32_t had = jc_map_contains(set->owner, v);
      jc_map_put(set->owner, v, jc_box(g_boolean, 1));
      r = had ? 0 : 1;
    }
  }
  if (locked) wrapper_exit(s);
  return r;
}

int32_t jc_set_remove(int64_t s, int64_t v) {
  if (is_cow_set_obj(s)) return jc_cow_set_remove(s, v);
  if (is_skipset_obj(s)) return jc_skipset_remove(s, v);
  if (is_treeset_obj(s)) return jc_treeset_remove(s, v);
  int64_t target; int32_t locked = wrapper_enter(s, 1, &target);
  int32_t r;
  if (target != s) {
    r = jc_set_remove(target, v);
  } else {
    if (s == 0) jc_throw_null();
    jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
    if (set == NULL || set->kind != 1) { r = 0; }
    else {
      int32_t had = jc_map_contains(set->owner, v);
      jc_map_remove(set->owner, v);
      r = had;
    }
  }
  if (locked) wrapper_exit(s);
  return r;
}

int64_t jc_set_iterator(int64_t s) {
#ifdef JC_DEBUG
  if (s != 0) {
    jc_class *jk = jc_class_of(s);
    if (jk != NULL && jk->name != NULL && strcmp(jk->name, "jc/JdiEventSet") == 0)
      return jc_jdi_eventset_eventIterator(s);
  }
#endif
  if (is_cow_set_obj(s)) return jc_cow_set_iterator(s);
  if (is_skipset_obj(s)) return jc_skipset_iterator(s);
  if (is_treeset_obj(s)) return jc_treeset_iterator(s);
  int32_t unmod = wrapper_is_unmod(wrapper_kind(s));
  int64_t target; int32_t locked = wrapper_enter(s, 0, &target);
  int64_t r;
  if (target != s) {
    r = jc_set_iterator(target);
  } else {
    if (s == 0) jc_throw_null();
    jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
    r = iter_new("java/util/Iterator", set->kind, set->owner);
    jc_iter *dst = *(jc_iter **)((char *)(intptr_t)r + 8);
    if (dst != NULL) dst->guard = set->guard;
  }
  if (unmod) {
    jc_iter *it = *(jc_iter **)((char *)(intptr_t)r + 8);
    if (it != NULL) it->unmod = 1;
  }
  if (locked) wrapper_exit(s);
  return r;
}

int32_t jc_set_size(int64_t s) {
#ifdef JC_DEBUG
  if (s != 0) {
    jc_class *jk = jc_class_of(s);
    if (jk != NULL && jk->name != NULL && strcmp(jk->name, "jc/JdiEventSet") == 0)
      return jc_jdi_eventset_size(s);
  }
#endif
  if (is_cow_set_obj(s)) return jc_cow_set_size(s);
  if (is_skipset_obj(s)) return jc_skipset_size(s);
  if (is_treeset_obj(s)) return jc_treeset_size(s);
  int64_t target; int32_t locked = wrapper_enter(s, 0, &target);
  int32_t r;
  if (target != s) {
    r = jc_set_size(target);
  } else {
    if (s == 0) jc_throw_null();
    jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
    if (set == NULL) r = 0;
    else if (set->kind == 1 || set->kind == 2) r = jc_map_size(set->owner);
    else r = 0;
  }
  if (locked) wrapper_exit(s);
  return r;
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

void jc_hashset_init_cap_f(int64_t o, int32_t cap, int64_t loadFactor) {
  (void)cap;
  (void)loadFactor;
  jc_hashset_init(o);
}

void jc_hashset_init_coll(int64_t o, int64_t coll) {
  jc_hashset_init(o);
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(coll);
  for (int32_t i = 0; i < l->size; i++) jc_set_add(o, l->elems[i]);
}

int32_t jc_set_addAll(int64_t o, int64_t coll) {
  if (is_cow_set_obj(o)) return jc_cow_set_addAll(o, coll);
  if (o == 0 || coll == 0) jc_throw_null();
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  int32_t changed = 0;
  if (target != o) {
    changed = jc_set_addAll(target, coll);
  } else if (is_skipset_obj(o)) {
    jc_list *l = (jc_list *)(intptr_t)coll_to_list(coll);
    for (int32_t i = 0; i < l->size; i++) {
      if (jc_skipset_add(o, l->elems[i])) changed = 1;
    }
  } else if (is_treeset_obj(o)) {
    jc_list *l = (jc_list *)(intptr_t)coll_to_list(coll);
    for (int32_t i = 0; i < l->size; i++) {
      if (jc_treeset_add(o, l->elems[i])) changed = 1;
    }
  } else {
    jc_list *l = (jc_list *)(intptr_t)coll_to_list(coll);
    for (int32_t i = 0; i < l->size; i++) {
      if (jc_set_add(o, l->elems[i])) changed = 1;
    }
  }
  if (locked) wrapper_exit(o);
  return changed;
}

int32_t jc_set_containsAll(int64_t s, int64_t other) {
  if (other == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
  for (int32_t i = 0; i < l->size; i++) {
    if (!jc_set_contains(s, l->elems[i])) return 0;
  }
  return 1;
}

int32_t jc_set_removeAll(int64_t s, int64_t other) {
  if (other == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
  int32_t changed = 0;
  for (int32_t i = 0; i < l->size; i++) {
    if (jc_set_remove(s, l->elems[i])) changed = 1;
  }
  return changed;
}

int32_t jc_set_retainAll(int64_t s, int64_t other) {
  if (other == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
  int32_t changed = 0;
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set == NULL) return 0;
  int64_t it = jc_set_iterator(s);
  int64_t out = (int64_t)(intptr_t)jc_alloc(g_list_class);
  jc_list_init(out);
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    int32_t keep = 0;
    for (int32_t i = 0; i < l->size; i++) {
      if (key_equals(v, l->elems[i])) { keep = 1; break; }
    }
    if (!keep) { jc_set_remove(s, v); changed = 1; }
    else jc_list_add(out, v);
  }
  return changed;
}

void jc_set_clear(int64_t o) {
  if (is_cow_set_obj(o)) { jc_cow_set_clear(o); return; }
  if (is_skipset_obj(o)) { jc_skipset_clear(o); return; }
  if (is_treeset_obj(o)) { jc_map_clear(treeset_map(o)); return; }
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) jc_set_clear(target);
  else {
    if (o == 0) jc_throw_null();
    jc_iter *set = *(jc_iter **)((char *)(intptr_t)o + 8);
    if (set != NULL) jc_map_clear(set->owner);
  }
  if (locked) wrapper_exit(o);
}

int32_t jc_set_contains(int64_t s, int64_t v) {
  if (is_cow_set_obj(s)) return jc_cow_set_contains(s, v);
  if (is_skipset_obj(s)) return jc_skipset_contains(s, v);
  if (is_treeset_obj(s)) return jc_treeset_contains(s, v);
  int64_t target; int32_t locked = wrapper_enter(s, 0, &target);
  int32_t r;
  if (target != s) r = jc_set_contains(target, v);
  else {
    if (s == 0) jc_throw_null();
    jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
    r = (set != NULL && set->kind == 1) ? jc_map_contains(set->owner, v) : 0;
  }
  if (locked) wrapper_exit(s);
  return r;
}

static int64_t make_entry(int64_t map, int32_t idx);

static int32_t jc_spliter_iter_has_next(jc_iter *it);
static int64_t jc_spliter_iter_next_boxed(jc_iter *it);

static int jc_iter_is_native(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return 0;
  return strcmp(k->name, "java/util/Iterator") == 0 ||
         strcmp(k->name, "jc/SpliteratorIterator") == 0;
}

static void *compiled_iter_method(int64_t o, const char *name, const char *desc) {
  if (o == 0) return NULL;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return NULL;
  if (strcmp(k->name, "java/util/Iterator") == 0 ||
      strcmp(k->name, "jc/SpliteratorIterator") == 0) return NULL;
  return jc_reflect_method_fn(k, name, desc);
}

int32_t jc_iter_hasNext(int64_t o) {
#ifdef JC_DEBUG
  if (o != 0) {
    jc_class *jk = jc_class_of(o);
    if (jk != NULL && jk->name != NULL && strcmp(jk->name, "jc/JdiEventIterator") == 0)
      return jc_jdi_eventiter_hasNext(o);
  }
#endif
  void *fn = compiled_iter_method(o, "hasNext", "()Z");
  if (fn != NULL) {
    int64_t args[1] = {o}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      return 0;
    }
    return res != 0;
  }
  if (o != 0 && !jc_iter_is_native(o)) {
    jc_class *k = jc_class_of(o);
    void *ifn = jc_itab_lookup_opt(k, jc_class_for_name("java/util/Iterator"),
                                   "hasNext", "()Z");
    if (ifn != NULL) return ((int32_t (*)(int64_t))ifn)(o);
  }
  jc_iter *it = iter_of(o);
  if (it->kind == 4) return jc_spliter_iter_has_next(it);
  if (it->kind == 0) return it->idx < jc_coll_size(it->owner);
  if (it->kind == 3) return it->idx >= 0 && it->idx < jc_coll_size(it->owner);
  return it->idx < jc_map_size(it->owner);
}

int64_t jc_iter_next(int64_t o) {
#ifdef JC_DEBUG
  if (o != 0) {
    jc_class *jk = jc_class_of(o);
    if (jk != NULL && jk->name != NULL && strcmp(jk->name, "jc/JdiEventIterator") == 0)
      return jc_jdi_eventiter_next(o);
  }
#endif
  void *fn = compiled_iter_method(o, "next", "()Ljava/lang/Object;");
  if (fn != NULL) {
    int64_t args[1] = {o}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      return 0;
    }
    return res;
  }
  if (o != 0 && !jc_iter_is_native(o)) {
    jc_class *k = jc_class_of(o);
    void *ifn = jc_itab_lookup_opt(k, jc_class_for_name("java/util/Iterator"),
                                   "next", "()Ljava/lang/Object;");
    if (ifn != NULL) return ((int64_t (*)(int64_t))ifn)(o);
  }
  jc_iter *it = iter_of(o);
  if (it->kind == 4) return jc_spliter_iter_next_boxed(it);
  if (it->kind == 0) {
    if (!jc_iter_hasNext(o)) {
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "no more elements");
    }
    it->last = it->idx;
    it->canRemove = 1;
    return jc_list_get(it->owner, it->idx++);
  }
  if (it->kind == 3) {
    if (it->idx < 0 || it->idx >= jc_coll_size(it->owner)) {
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "no more elements");
    }
    it->last = it->idx;
    it->canRemove = 1;
    return jc_list_get(it->owner, it->idx--);
  }
  int32_t total = jc_map_size(it->owner);
  int32_t desc = skipmap_is_desc_class(it->owner);
  int32_t at = desc ? total - 1 - it->idx : it->idx;
  if (it->kind == 2) {
    if (it->idx >= total) {
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "no more elements");
    }
    jc_map *m = (jc_map *)(intptr_t)it->owner;
    it->lastKey = m->keys[at];
    it->canRemove = 1;
    it->idx++;
    return make_entry_guard(it->owner, at, it->guard);
  }
  if (it->idx >= total) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "no more elements");
  }
  jc_map *m = (jc_map *)(intptr_t)it->owner;
  it->lastKey = m->keys[at];
  it->canRemove = 1;
  it->idx++;
  return m->keys[at];
}

void jc_iter_remove(int64_t o) {
  if (o != 0 && !jc_iter_is_native(o)) {
    void *fn = compiled_iter_method(o, "remove", "()V");
    if (fn != NULL) {
      int64_t args[1] = {o}, res = 0, exc = 0;
      if (jc_java_call_caught(fn, 1, args, 0, &res, &exc) != 0 && exc != 0) jc_throw(exc);
      return;
    }
    jc_class *k = jc_class_of(o);
    void *ifn = jc_itab_lookup_opt(k, jc_class_for_name("java/util/Iterator"),
                                   "remove", "()V");
    if (ifn != NULL) { ((void (*)(int64_t))ifn)(o); return; }
  }
  jc_iter *it = iter_of(o);
  if (it->kind == 4) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "remove");
  }
  if (it->unmod) unmod_throw();
  if (!it->canRemove) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "remove");
  }
  if (it->kind == 0) {
    int64_t last = it->last;
    jc_list_remove_at(it->owner, (int32_t)last);
    it->idx--;
    it->canRemove = 0;
    return;
  }
  if (it->kind == 3) {
    jc_list_remove_at(it->owner, it->last);
    it->canRemove = 0;
    return;
  }
  jc_map_remove(it->owner, it->lastKey);
  it->idx--;
  it->canRemove = 0;
}

/* ----------------------------------------------------------- numbers */

int32_t jc_number_int(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  void *fn = jc_reflect_method_fn(obj->klass, "intValue", "()I");
  if (fn != NULL) return (int32_t)((int64_t (*)(int64_t))fn)(o);
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) {
    return (int32_t)jc_bigdec_intValue(o);
  }
  if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return jc_bigint_intValue(o);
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
  void *fn = jc_reflect_method_fn(obj->klass, "longValue", "()J");
  if (fn != NULL) return ((int64_t (*)(int64_t))fn)(o);
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) {
    return jc_bigdec_longValue(o);
  }
  if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return jc_bigint_longValue(o);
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
  void *fn = jc_reflect_method_fn(obj->klass, "doubleValue", "()D");
  if (fn != NULL) return ((int64_t (*)(int64_t))fn)(o);
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) {
    return jc_bigdec_doubleValue(o);
  }
  if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return jc_bigint_doubleValue(o);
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
  void *fn = jc_reflect_method_fn(obj->klass, "floatValue", "()F");
  if (fn != NULL) return (uint32_t)((int64_t (*)(int64_t))fn)(o);
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) {
    return jc_bigdec_floatValue(o);
  }
  if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) {
    return jc_bigint_floatValue(o);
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

static int32_t reflect_prim_kind_from_desc(char desc) {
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

static int32_t reflect_boxed_kind(jc_class *k) {
  if (k == NULL || k->name == NULL) return -1;
  const char *n = k->name;
  if (strcmp(n, "java/lang/Boolean") == 0) return 0;
  if (strcmp(n, "java/lang/Byte") == 0) return 1;
  if (strcmp(n, "java/lang/Character") == 0) return 2;
  if (strcmp(n, "java/lang/Short") == 0) return 3;
  if (strcmp(n, "java/lang/Integer") == 0) return 4;
  if (strcmp(n, "java/lang/Long") == 0) return 5;
  if (strcmp(n, "java/lang/Float") == 0) return 6;
  if (strcmp(n, "java/lang/Double") == 0) return 7;
  return -1;
}

static int32_t reflect_prim_widens(int32_t src, int32_t dst) {
  if (src < 0 || dst < 0) return 0;
  if (src == dst) return 1;
  switch (src) {
    case 1: return dst == 3 || dst == 4 || dst == 5 || dst == 6 || dst == 7;
    case 2: return dst == 4 || dst == 5 || dst == 6 || dst == 7;
    case 3: return dst == 4 || dst == 5 || dst == 6 || dst == 7;
    case 4: return dst == 5 || dst == 6 || dst == 7;
    case 5: return dst == 6 || dst == 7;
    case 6: return dst == 7;
    default: return 0;
  }
}

int64_t jc_reflect_array_get(int64_t arr, int32_t idx) {
  if (arr == 0) jc_throw_null();
  jc_class *ak = jc_class_of(arr);
  if (ak == NULL || ak->kind != JC_KIND_ARRAY || ak->name == NULL || ak->name[0] != '[') {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Argument is not an array");
    return 0;
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (idx < 0 || idx >= a->length) jc_throw_aioobe();
  char *p = a->data + (size_t)idx * (size_t)a->elem_size;
  int32_t box = array_box_class(ak->name);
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
  jc_class *ak = jc_class_of(arr);
  if (ak == NULL || ak->kind != JC_KIND_ARRAY || ak->name == NULL || ak->name[0] != '[') {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Argument is not an array");
    return;
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (idx < 0 || idx >= a->length) jc_throw_aioobe();
  char *p = a->data + (size_t)idx * (size_t)a->elem_size;
  int32_t comp = reflect_prim_kind_from_desc(ak->name[1]);
  if (comp >= 0) {
    if (v == 0) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), NULL);
      return;
    }
    int32_t src = reflect_boxed_kind(jc_class_of(v));
    if (src < 0 || !reflect_prim_widens(src, comp)) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "argument type mismatch");
      return;
    }
    int64_t raw = boxed_value((jc_object *)(intptr_t)v);
    jc_reflect_array_set_prim(arr, idx, raw, src);
    return;
  }
  if (v != 0) {
    jc_class *component = ak->component != NULL ? ak->component : NULL;
    if (component == NULL || !jc_instanceof(v, component)) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "array element type mismatch");
      return;
    }
  }
  *((int64_t *)p) = v;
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
  if (jc_class_isPrimitive(k)) return 0;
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
  int32_t start = jc_vm_arg_start();
  if (start < 1) start = 1;
  int32_t n = argc > start ? argc - start : 0;
#ifdef _WIN32
  /* The CRT main() receives arguments in the ANSI code page; recover the
     original UTF-16 command line so non-ASCII paths/args survive. */
  int wargc = 0;
  LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
  if (wargv != NULL && wargc > 0) {
    n = wargc > start ? wargc - start : 0;
    jc_array *wa = (jc_array *)jc_newarray(arr_cls, n, 8);
    int64_t *wslots = (int64_t *)wa->data;
    for (int32_t i = 0; i < n; i++) {
      const uint16_t *w = (const uint16_t *)wargv[i + start];
      size_t wl = 0;
      while (w[wl] != 0) wl++;
      char *u = jc_utf16_to_utf8_dup(w, wl);
      if (u == NULL) {
        wslots[i] = jc_string_from_utf8(argv != NULL && i + start < argc ? argv[i + start] : "", 0);
      } else {
        wslots[i] = jc_string_from_utf8(u, (int32_t)strlen(u));
        free(u);
      }
    }
    LocalFree(wargv);
    return (int64_t)(intptr_t)wa;
  }
  if (wargv != NULL) LocalFree(wargv);
#endif
  jc_array *a = (jc_array *)jc_newarray(arr_cls, n, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) {
    const char *arg = argv[i + start];
    slots[i] = jc_string_from_utf8(arg, (int32_t)strlen(arg));
  }
  return (int64_t)(intptr_t)a;
}

static int64_t new_printstream(FILE *fp) {
  jc_object *o = (jc_object *)jc_alloc(g_printstream);
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = JC_WK_FILE;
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

void jc_println_nl(void) { fputs(JC_LINE_SEP, stdout); }
void jc_println_str(int64_t s) { jc_print_str(s); fputs(JC_LINE_SEP, stdout); }
void jc_println_int(int32_t v) { printf("%d", v); fputs(JC_LINE_SEP, stdout); }
void jc_println_long(int64_t v) { printf("%lld", (long long)v); fputs(JC_LINE_SEP, stdout); }
void jc_println_char(int32_t c) { jc_print_char(c); fputs(JC_LINE_SEP, stdout); }
void jc_println_bool(int32_t v) { fputs(v ? "true" : "false", stdout); fputs(JC_LINE_SEP, stdout); }
void jc_println_float(int64_t b) { jc_print_float(b); fputs(JC_LINE_SEP, stdout); }
void jc_println_double(int64_t b) { jc_print_double(b); fputs(JC_LINE_SEP, stdout); }
void jc_println_obj(int64_t o) { jc_print_obj(o); fputs(JC_LINE_SEP, stdout); }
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
    char msg[300];
    if (radix == 10) {
      snprintf(msg, sizeof msg, "For input string: \"%s\"", buf);
    } else {
      snprintf(msg, sizeof msg, "For input string: \"%s\" under radix %d", buf, radix);
    }
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), msg);
  }
  return (int64_t)v;
}

int32_t jc_string_to_int(int64_t s) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "Cannot parse null string");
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
int64_t jc_integer_valueOf(int32_t v) { return jc_box(g_integer, v); }
int64_t jc_integer_getInteger(int64_t name, int32_t def) {
  if (name == 0) jc_throw_null();
  int64_t prop = jc_system_getProperty(name);
  if (prop == 0) return jc_box(g_integer, def);
  jc_string *str = (jc_string *)(intptr_t)prop;
  int32_t neg = 0, i = 0;
  while (i < str->length && str->chars[i] <= ' ') i++;
  if (i < str->length && (str->chars[i] == '-' || str->chars[i] == '+')) {
    neg = str->chars[i] == '-';
    i++;
  }
  if (i >= str->length) return jc_box(g_integer, def);
  int64_t v = 0;
  for (; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < '0' || c > '9') return jc_box(g_integer, def);
    v = v * 10 + (int64_t)(c - '0');
    if (v > 2147483648LL) return jc_box(g_integer, def);
  }
  if (neg) v = -v;
  if (v < -2147483648LL || v > 2147483647LL) return jc_box(g_integer, def);
  return jc_box(g_integer, (int32_t)v);
}
int64_t jc_long_valueOf_str(int64_t s) { return jc_box(g_long, jc_string_to_long(s)); }

int32_t jc_string_to_int_radix(int64_t s, int32_t radix) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "Cannot parse null string");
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
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), rmsg);
  }
  return (int32_t)parse_checked(buf, radix, INT32_MIN, INT32_MAX);
}

int64_t jc_string_to_long_radix(int64_t s, int32_t radix) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "Cannot parse null string");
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
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), rmsg);
  }
  return parse_checked(buf, radix, INT64_MIN, INT64_MAX);
}

int64_t jc_string_to_long(int64_t s) {
  if (s == 0) {
    jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "Cannot parse null string");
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
  return class_is_assignable(k, sub);
}

int64_t jc_class_getName(jc_class *k) {
  if (!k) jc_throw_null();
  const char *hidden = jc_dynamic_hidden_display_name(k);
  if (hidden != NULL) return jc_string_from_utf8(hidden, (int32_t)strlen(hidden));
  const char *n = k->name;
  char buf[256];
  size_t i = 0;
  for (; n[i] && i < sizeof buf - 1; i++) buf[i] = n[i] == '/' ? '.' : n[i];
  buf[i] = 0;
  return jc_string_from_utf8(buf, (int32_t)i);
}

int32_t jc_class_isHidden(int64_t cls) {
  if (cls == 0) return 0;
  return jc_dynamic_is_hidden((jc_class *)(intptr_t)cls);
}

int64_t jc_throwable_to_string(int64_t o) {
  if (o == 0) return jc_string_from_utf8("null", 4);
  jc_throwable *t = (jc_throwable *)(intptr_t)o;
  const char *n = t->klass ? t->klass->name : "?";
  char buf[256];
  size_t len = 0;
  for (; n[len] && len < sizeof buf - 1; len++) buf[len] = n[len] == '/' ? '.' : n[len];
  buf[len] = 0;
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8(buf, (int32_t)len));
  if (t->message) {
    jc_sb_append_str(sb, jc_string_from_utf8(": ", 2));
    jc_sb_append_str(sb, (int64_t)(intptr_t)t->message);
  }
  return jc_sb_to_string(sb);
}

/* ---------------------------------------------------------------- Object */

static int is_type_mirror_name(const char *name) {
  return name != NULL &&
         (strcmp(name, "jc/ParameterizedTypeImpl") == 0 ||
          strcmp(name, "jc/GenericArrayTypeImpl") == 0 ||
          strcmp(name, "jc/WildcardTypeImpl") == 0 ||
          strcmp(name, "jc/TypeVariableImpl") == 0);
}

int32_t jc_obj_hashCode(int64_t o) {
  if (o == 0) return 0;
  if (jc_is_class_ptr(o)) return (int32_t)((uint64_t)o >> 4);
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (!jc_is_class_object(o) && obj->klass && jc_proxy_class_is_proxy_ptr(obj->klass))
    return jc_proxy_dispatch_hashCode(o);
  if (g_string && obj->klass == g_string) return jc_str_hashCode(o);
  if (is_boxed(obj->klass)) return jc_box_hashCode(o);
#ifdef JC_DEBUG
  if (obj->klass && obj->klass->name && strncmp(obj->klass->name, "jc/Jdi", 6) == 0)
    return jc_jdi_mirror_hashCode(o);
#endif
  if (obj->klass && obj->klass->name) {
    if (strcmp(obj->klass->name, "java/lang/StackTraceElement") == 0) return jc_ste_hashCode(o);
    if (is_type_mirror_name(obj->klass->name)) return jc_type_hashCode(o);
    if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) return jc_bigint_hashCode(o);
    if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) return jc_bigdec_hashCode(o);
    if (strcmp(obj->klass->name, "java/math/MathContext") == 0) return jc_mathcontext_hashCode(o);
    if (strcmp(obj->klass->name, "java/net/InetAddress") == 0 ||
        strcmp(obj->klass->name, "java/net/Inet4Address") == 0 ||
        strcmp(obj->klass->name, "java/net/Inet6Address") == 0) return jc_inet_hashCode(o);
    if (strcmp(obj->klass->name, "java/net/NetworkInterface") == 0) return jc_ni_hashCode(o);
    if (strcmp(obj->klass->name, "java/net/UnixDomainSocketAddress") == 0) return jc_unixaddr_hashCode(o);
    if (class_hierarchy_has(obj->klass, "java/text/ParsePosition")) return jc_parsepos_hashCode(o);
    if (class_hierarchy_has(obj->klass, "java/text/FieldPosition")) return jc_fieldpos_hashCode(o);
    if (class_hierarchy_has(obj->klass, "java/text/AttributedCharacterIterator$Attribute")) return jc_attr_hashCode(o);
    if (strcmp(obj->klass->name, "java/util/jar/Attributes$Name") == 0) return jc_jattr_name_hashCode(o);
    if (strcmp(obj->klass->name, "java/util/AbstractMap$SimpleEntry") == 0 ||
        strcmp(obj->klass->name, "java/util/AbstractMap$SimpleImmutableEntry") == 0)
      return jc_simpleentry_hashCode(o);
    if (strcmp(obj->klass->name, "java/util/jar/Attributes") == 0) return jc_jattrs_hashCode(o);
    if (strcmp(obj->klass->name, "java/util/jar/Manifest") == 0) return jc_manifest_hashCode(o);
    if (strcmp(obj->klass->name, "javax/management/ObjectName") == 0) return jc_jmx_objname_hashCode(o);
    if (strcmp(obj->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
        strcmp(obj->klass->name, "javax/management/openmbean/CompositeType") == 0) return jc_mgmt_opentype_hashCode(o);
    if (strcmp(obj->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0) return jc_mgmt_cd_hashCode(o);
    if (strcmp(obj->klass->name, "com/sun/management/GcInfo") == 0) return jc_mgmt_gcinfo_hashCode(o);
    if (strcmp(obj->klass->name, "javax/naming/CompositeName") == 0 ||
        strcmp(obj->klass->name, "javax/naming/CompoundName") == 0 ||
        strcmp(obj->klass->name, "javax/naming/ldap/LdapName") == 0) return jc_jndi_name_hashCode(o);
    if (strcmp(obj->klass->name, "javax/naming/ldap/Rdn") == 0) return jc_jndi_rdn_hashCode(o);
    if (strcmp(obj->klass->name, "javax/naming/RefAddr") == 0 ||
        strcmp(obj->klass->name, "javax/naming/StringRefAddr") == 0 ||
        strcmp(obj->klass->name, "javax/naming/BinaryRefAddr") == 0) return jc_jndi_refaddr_hashCode(o);
    if (strcmp(obj->klass->name, "javax/naming/Reference") == 0 ||
        strcmp(obj->klass->name, "javax/naming/LinkRef") == 0) return jc_jndi_reference_hashCode(o);
    if (strcmp(obj->klass->name, "javax/naming/directory/BasicAttribute") == 0) return jc_jndi_attr_hashCode(o);
    if (strcmp(obj->klass->name, "java/rmi/server/RemoteObject") == 0 ||
        strcmp(obj->klass->name, "java/rmi/server/RemoteServer") == 0 ||
        strcmp(obj->klass->name, "java/rmi/server/UnicastRemoteObject") == 0 ||
        strcmp(obj->klass->name, "java/rmi/server/RemoteStub") == 0) return jc_rmi_remoteobject_hashCode(o);
    if (strcmp(obj->klass->name, "java/rmi/server/ObjID") == 0) return jc_rmi_objid_hashCode(o);
    if (strcmp(obj->klass->name, "java/rmi/server/UID") == 0) return jc_rmi_uid_hashCode(o);
    if (strcmp(obj->klass->name, "java/rmi/dgc/VMID") == 0 || strcmp(obj->klass->name, "java/rmi/dgc/Lease") == 0)
      return jc_rmi_vmid_hashCode(o);
    if (strcmp(obj->klass->name, "java/rmi/MarshalledObject") == 0) return jc_rmi_marshalled_hashCode(o);
  }
  return (int32_t)((uint64_t)o >> 4);
}

int32_t jc_obj_equals(int64_t a, int64_t b) {
  if (a != 0 && !jc_is_class_ptr(a) && !jc_is_class_object(a)) {
    jc_object *xo = (jc_object *)(intptr_t)a;
    if (xo->klass && jc_proxy_class_is_proxy_ptr(xo->klass))
      return jc_proxy_dispatch_equals(a, b);
  }
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (jc_is_class_ptr(a) || jc_is_class_ptr(b)) return 0;
  jc_object *x = (jc_object *)(intptr_t)a;
  jc_object *y = (jc_object *)(intptr_t)b;
  if (x->klass == g_string && y->klass == g_string) return jc_str_equals(a, b);
  if (is_boxed(x->klass) && x->klass == y->klass) return jc_box_equals(a, b);
#ifdef JC_DEBUG
  if (x->klass && y->klass && x->klass->name && y->klass->name &&
      strncmp(x->klass->name, "jc/Jdi", 6) == 0 && strncmp(y->klass->name, "jc/Jdi", 6) == 0)
    return jc_jdi_mirror_equals(a, b);
#endif
  if (x->klass && y->klass && x->klass->name && y->klass->name) {
    if (strcmp(x->klass->name, "java/lang/StackTraceElement") == 0) return jc_ste_equals(a, b);
    if (is_type_mirror_name(x->klass->name) || is_type_mirror_name(y->klass->name))
      return jc_type_equals(a, b);
    if (strcmp(x->klass->name, "java/math/BigInteger") == 0) return jc_bigint_equals(a, b);
    if (strcmp(x->klass->name, "java/math/BigDecimal") == 0) return jc_bigdec_equals(a, b);
    if (strcmp(x->klass->name, "java/math/MathContext") == 0) return jc_mathcontext_equals(a, b);
    if (strncmp(x->klass->name, "jc/Anno$", 8) == 0) return (int32_t)jc_anno_equals(a, b);
    if (strcmp(x->klass->name, "java/net/InetAddress") == 0 ||
        strcmp(x->klass->name, "java/net/Inet4Address") == 0 ||
        strcmp(x->klass->name, "java/net/Inet6Address") == 0) {
      const char *yn = y->klass->name;
      if (strcmp(yn, "java/net/InetAddress") == 0 ||
          strcmp(yn, "java/net/Inet4Address") == 0 ||
          strcmp(yn, "java/net/Inet6Address") == 0) return jc_inet_equals(a, b);
      return 0;
    }
    if (strcmp(x->klass->name, "java/net/NetworkInterface") == 0) return jc_ni_equals(a, b);
    if (strcmp(x->klass->name, "java/net/UnixDomainSocketAddress") == 0) return jc_unixaddr_equals(a, b);
    if (class_hierarchy_has(x->klass, "java/text/ParsePosition"))
      return class_hierarchy_has(y->klass, "java/text/ParsePosition") ? jc_parsepos_equals(a, b) : 0;
    if (class_hierarchy_has(x->klass, "java/text/FieldPosition"))
      return class_hierarchy_has(y->klass, "java/text/FieldPosition") ? jc_fieldpos_equals(a, b) : 0;
    if (class_hierarchy_has(x->klass, "java/text/AttributedCharacterIterator$Attribute"))
      return class_hierarchy_has(y->klass, "java/text/AttributedCharacterIterator$Attribute") ? jc_attr_equals(a, b) : 0;
    if (strcmp(x->klass->name, "java/util/jar/Attributes$Name") == 0)
      return strcmp(y->klass->name, "java/util/jar/Attributes$Name") == 0 ? jc_jattr_name_equals(a, b) : 0;
    if (strcmp(x->klass->name, "java/util/jar/Attributes") == 0)
      return jc_jattrs_equals(a, b);
    if (strcmp(x->klass->name, "java/util/jar/Manifest") == 0)
      return jc_manifest_equals(a, b);
    if (strcmp(x->klass->name, "javax/management/ObjectName") == 0) return jc_jmx_objname_equals(a, b);
    if ((strcmp(x->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
         strcmp(x->klass->name, "javax/management/openmbean/CompositeType") == 0) &&
        (strcmp(y->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
         strcmp(y->klass->name, "javax/management/openmbean/CompositeType") == 0)) return jc_mgmt_opentype_equals(a, b);
    if (strcmp(x->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0 &&
        strcmp(y->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0) return jc_mgmt_cd_equals(a, b);
    if (strcmp(x->klass->name, "com/sun/management/GcInfo") == 0 &&
        strcmp(y->klass->name, "com/sun/management/GcInfo") == 0) return jc_mgmt_gcinfo_equals(a, b);
    if ((strcmp(x->klass->name, "javax/naming/CompositeName") == 0 ||
         strcmp(x->klass->name, "javax/naming/CompoundName") == 0 ||
         strcmp(x->klass->name, "javax/naming/ldap/LdapName") == 0) &&
        (strcmp(y->klass->name, "javax/naming/CompositeName") == 0 ||
         strcmp(y->klass->name, "javax/naming/CompoundName") == 0 ||
         strcmp(y->klass->name, "javax/naming/ldap/LdapName") == 0)) return jc_jndi_name_equals(a, b);
    if (strcmp(x->klass->name, "javax/naming/ldap/Rdn") == 0 &&
        strcmp(y->klass->name, "javax/naming/ldap/Rdn") == 0) return jc_jndi_rdn_equals(a, b);
    if ((strcmp(x->klass->name, "javax/naming/RefAddr") == 0 ||
         strcmp(x->klass->name, "javax/naming/StringRefAddr") == 0 ||
         strcmp(x->klass->name, "javax/naming/BinaryRefAddr") == 0) &&
        (strcmp(y->klass->name, "javax/naming/RefAddr") == 0 ||
         strcmp(y->klass->name, "javax/naming/StringRefAddr") == 0 ||
         strcmp(y->klass->name, "javax/naming/BinaryRefAddr") == 0)) return jc_jndi_refaddr_equals(a, b);
    if ((strcmp(x->klass->name, "javax/naming/Reference") == 0 ||
         strcmp(x->klass->name, "javax/naming/LinkRef") == 0) &&
        (strcmp(y->klass->name, "javax/naming/Reference") == 0 ||
         strcmp(y->klass->name, "javax/naming/LinkRef") == 0)) return jc_jndi_reference_equals(a, b);
    if (strcmp(x->klass->name, "javax/naming/directory/BasicAttribute") == 0 &&
        strcmp(y->klass->name, "javax/naming/directory/BasicAttribute") == 0) return jc_jndi_attr_equals(a, b);
    if ((strcmp(x->klass->name, "java/rmi/server/RemoteObject") == 0 ||
         strcmp(x->klass->name, "java/rmi/server/RemoteServer") == 0 ||
         strcmp(x->klass->name, "java/rmi/server/UnicastRemoteObject") == 0 ||
         strcmp(x->klass->name, "java/rmi/server/RemoteStub") == 0) &&
        (strcmp(y->klass->name, "java/rmi/server/RemoteObject") == 0 ||
         strcmp(y->klass->name, "java/rmi/server/RemoteServer") == 0 ||
         strcmp(y->klass->name, "java/rmi/server/UnicastRemoteObject") == 0 ||
         strcmp(y->klass->name, "java/rmi/server/RemoteStub") == 0)) return jc_rmi_remoteobject_equals(a, b);
    if (strcmp(x->klass->name, "java/rmi/server/ObjID") == 0 &&
        strcmp(y->klass->name, "java/rmi/server/ObjID") == 0) return jc_rmi_objid_equals(a, b);
    if (strcmp(x->klass->name, "java/rmi/server/UID") == 0 &&
        strcmp(y->klass->name, "java/rmi/server/UID") == 0) return jc_rmi_uid_equals(a, b);
    if ((strcmp(x->klass->name, "java/rmi/dgc/VMID") == 0 || strcmp(x->klass->name, "java/rmi/dgc/Lease") == 0) &&
        (strcmp(y->klass->name, "java/rmi/dgc/VMID") == 0 || strcmp(y->klass->name, "java/rmi/dgc/Lease") == 0))
      return jc_rmi_vmid_equals(a, b);
    if (strcmp(x->klass->name, "java/rmi/MarshalledObject") == 0 &&
        strcmp(y->klass->name, "java/rmi/MarshalledObject") == 0) return jc_rmi_marshalled_equals(a, b);
  }
  return 0;
}

static const char *class_simple_name(jc_class *k) {
  const char *n = k->name;
  const char *slash = strrchr(n, '/');
  return slash ? slash + 1 : n;
}

static int64_t boxed_normalize(jc_class *k, int64_t v) {
  if (k == g_byte) return (int64_t)(int8_t)v;
  if (k == g_short) return (int64_t)(int16_t)v;
  if (k == g_character) return (int64_t)(uint16_t)v;
  if (k == g_boolean) return v != 0 ? 1 : 0;
  return v;
}

static int64_t boxed_value(jc_object *obj) {
  int64_t v;
  memcpy(&v, (char *)obj + 8, 8);
  return boxed_normalize(obj->klass, v);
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
  if (k == g_byte) return jc_int_to_string((int32_t)(int8_t)v);
  if (k == g_short) return jc_int_to_string((int32_t)(int16_t)v);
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

static jc_class *registered_class_object(int64_t o) {
  for (int32_t i = 0; i < g_class_count; i++) {
    if ((int64_t)(intptr_t)g_classes[i] == o) return g_classes[i];
  }
  if (o != 0 && (jc_is_runtime_class_ptr(o) || jc_dynamic_is_class_ptr(o)))
    return (jc_class *)(intptr_t)o;
  for (int32_t i = 0; i < g_dyn_count; i++) {
    if ((int64_t)(intptr_t)g_dyn_classes[i] == o) return g_dyn_classes[i];
  }
  return NULL;
}

int32_t jc_is_class_object(int64_t o) {
  if (o == 0 || !jc_class_bloom_maybe((uint64_t)o)) return 0;
  return registered_class_object(o) != NULL;
}

int64_t jc_obj_toString(int64_t o) {
  if (o == 0) return jc_string_from_utf8("null", 4);
  jc_class *rk = (jc_is_class_object(o) || jc_is_class_ptr(o)) ? NULL : jc_class_of(o);
  if (rk != NULL && jc_proxy_class_is_proxy_ptr(rk))
    return jc_proxy_dispatch_toString(o);
#ifdef JC_DEBUG
  if (rk != NULL && rk->name != NULL && strncmp(rk->name, "jc/Jdi", 6) == 0)
    return jc_jdi_object_toString(o);
#endif
  if (rk != NULL && rk->name != NULL) {
    const char *rn = rk->name;
    if (strcmp(rn, "java/lang/StackTraceElement") == 0) return jc_ste_toString(o);
    if (strcmp(rn, "jdk/dynalink/NamedOperation") == 0) return jc_dynalink_named_toString(o);
    if (strcmp(rn, "jdk/dynalink/NamespaceOperation") == 0) return jc_dynalink_nsop_toString(o);
    if (strcmp(rn, "jdk/dynalink/CallSiteDescriptor") == 0) return jc_dynalink_csd_toString(o);
    if (strcmp(rn, "jdk/dynalink/beans/StaticClass") == 0) return jc_dynalink_staticclass_toString(o);
    if (strcmp(rn, "jdk/dynalink/beans/SimpleDynamicMethod") == 0) return jc_dynalink_sdm_toString(o);
    if (strncmp(rn, "jdk/incubator/vector/", 21) == 0) {
      const char *base = rn + 21;
      if (strstr(base, "Mask") != NULL) return jc_mask_to_string(o);
      if (strcmp(base, "AbstractSpecies") == 0) return jc_vector_species_to_string(o);
      if (strcmp(base, "VectorOperators$OperatorImpl") == 0) return jc_vector_op_to_string(o);
      if (strcmp(base, "VectorShape") == 0) return jc_vector_shape_to_string(o);
      if (strstr(base, "Vector") != NULL) return jc_vector_to_string(o);
    }
    if (strcmp(rn, "javax/naming/CompositeName") == 0 || strcmp(rn, "javax/naming/CompoundName") == 0 ||
        strcmp(rn, "javax/naming/ldap/LdapName") == 0)
      return jc_jndi_name_toString(o);
    if (strcmp(rn, "javax/naming/ldap/Rdn") == 0) return jc_jndi_rdn_toString(o);
    if (strcmp(rn, "javax/naming/directory/SearchResult") == 0) return jc_jndi_sr_toString(o);
    if (strcmp(rn, "javax/naming/Binding") == 0) return jc_jndi_binding_toString(o);
    if (strcmp(rn, "javax/naming/NameClassPair") == 0) return jc_jndi_ncp_toString(o);
    if (strcmp(rn, "javax/naming/Reference") == 0 || strcmp(rn, "javax/naming/LinkRef") == 0)
      return jc_jndi_reference_toString(o);
    if (strcmp(rn, "javax/naming/RefAddr") == 0 || strcmp(rn, "javax/naming/StringRefAddr") == 0 ||
        strcmp(rn, "javax/naming/BinaryRefAddr") == 0 || strcmp(rn, "jc/JndiRefAddr") == 0)
      return jc_jndi_refaddr_toString(o);
    if (strcmp(rn, "javax/naming/directory/BasicAttribute") == 0) return jc_jndi_attr_toString(o);
    if (strcmp(rn, "javax/naming/directory/BasicAttributes") == 0) return jc_jndi_attrs_toString(o);
    if (strcmp(rn, "java/rmi/server/RemoteObject") == 0 || strcmp(rn, "java/rmi/server/RemoteServer") == 0 ||
        strcmp(rn, "java/rmi/server/UnicastRemoteObject") == 0 || strcmp(rn, "java/rmi/server/RemoteStub") == 0)
      return jc_rmi_remoteobject_toString(o);
    if (strcmp(rn, "java/rmi/server/ObjID") == 0) return jc_rmi_objid_toString(o);
    if (strcmp(rn, "java/rmi/server/UID") == 0) return jc_rmi_uid_toString(o);
    if (strcmp(rn, "java/rmi/dgc/VMID") == 0 || strcmp(rn, "java/rmi/dgc/Lease") == 0)
      return jc_rmi_vmid_toString(o);
    if (strcmp(rn, "java/beans/PropertyChangeEvent") == 0 ||
        strcmp(rn, "java/beans/IndexedPropertyChangeEvent") == 0)
      return jc_pce_toString(o);
    if (strcmp(rn, "javax/accessibility/AccessibleStateSet") == 0)
      return jc_acc_states_toString(o);
    if (strcmp(rn, "javax/accessibility/AccessibleRelationSet") == 0)
      return jc_acc_rels_toString(o);
    if (strncmp(rn, "java/beans/", 12) == 0 && strstr(rn, "Descriptor") != NULL)
      return jc_fd_toString(o);
    if (strncmp(rn, "javax/accessibility/", 20) == 0 &&
        (strcmp(rn, "javax/accessibility/AccessibleRole") == 0 ||
         strcmp(rn, "javax/accessibility/AccessibleState") == 0 ||
         strcmp(rn, "javax/accessibility/AccessibleRelation") == 0))
      return jc_acc_bundle_toString(o);
    if (strcmp(rn, "sun/misc/Signal") == 0) return jc_sun_signal_toString(o);
    if (strcmp(rn, "java/awt/Point") == 0) return jc_pt_toString(o);
    if (strcmp(rn, "java/awt/Dimension") == 0) return jc_dim_toString(o);
    if (strcmp(rn, "java/awt/Rectangle") == 0) return jc_rect_toString(o);
    if (strncmp(rn, "java/awt/", 9) == 0) {
      extern int64_t jc_awt_obj_to_string(int64_t);
      int64_t av = jc_awt_obj_to_string(o);
      if (av != 0) return av;
    }
    if (strncmp(rn, "javax/print/", 12) == 0 || strncmp(rn, "javax/sound/", 12) == 0) {
      extern int64_t jc_ps_obj_toString(int64_t);
      int64_t pv = jc_ps_obj_toString(o);
      if (pv != 0) return pv;
    }
    if (strcmp(rn, "java/beans/PropertyChangeEvent") == 0 ||
        strcmp(rn, "java/beans/IndexedPropertyChangeEvent") == 0)
      return jc_evt_toString(o);
  }
  jc_class *co = registered_class_object(o);
  if (co != NULL) {
    const char *name = co->name;
    // Build a dotted name. Array descriptors stay in descriptor form.
    char buf[512];
    size_t n = 0;
    if (strcmp(name, "void") == 0 || strcmp(name, "int") == 0 || strcmp(name, "long") == 0 ||
        strcmp(name, "short") == 0 || strcmp(name, "byte") == 0 || strcmp(name, "char") == 0 ||
        strcmp(name, "boolean") == 0 || strcmp(name, "float") == 0 || strcmp(name, "double") == 0) {
      n = (size_t)snprintf(buf, sizeof buf, "%s", name);
    } else if (name[0] == '[') {
      const char *prefix = "class ";
      for (size_t i = 0; prefix[i] && n + 1 < sizeof buf; i++) buf[n++] = prefix[i];
      for (size_t i = 0; name[i] && n + 1 < sizeof buf; i++)
        buf[n++] = name[i] == '/' ? '.' : name[i];
      buf[n] = '\0';
    } else {
      const char *prefix = (co->flags & 2) ? "interface " : "class ";
      for (size_t i = 0; prefix[i] && n + 1 < sizeof buf; i++) buf[n++] = prefix[i];
      for (size_t i = 0; name[i] && n + 1 < sizeof buf; i++) buf[n++] = name[i] == '/' ? '.' : name[i];
    }
    return jc_string_from_utf8(buf, (int32_t)n);
  }
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/lang/Thread") == 0)
    return jc_thread_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/lang/ThreadGroup") == 0)
    return jc_threadgroup_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      (strcmp(obj->klass->name, "java/util/concurrent/StructuredTaskScope") == 0 ||
       strcmp(obj->klass->name, "java/util/concurrent/StructuredTaskScope$ShutdownOnFailure") == 0 ||
       strcmp(obj->klass->name, "java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess") == 0))
    return jc_scope_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/lang/Package") == 0)
    return jc_package_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/lang/Module") == 0)
    return jc_module_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/lang/ModuleLayer") == 0)
    return jc_module_layer_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor") == 0)
    return jc_module_descriptor_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "jc/GssNameImpl") == 0)
    return jc_gss_name_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "org/ietf/jgss/Oid") == 0)
    return jc_gss_oid_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "javax/security/auth/kerberos/KerberosPrincipal") == 0)
    return jc_krb_principal_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "javax/security/auth/Subject") == 0)
    return jc_subject_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/security/ProtectionDomain") == 0)
    return jc_domain_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "java/security/CodeSource") == 0)
    return jc_codesource_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "javax/security/auth/x500/X500Principal") == 0)
    return jc_x500_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      (strcmp(obj->klass->name, "java/security/cert/X509Certificate") == 0 ||
       strcmp(obj->klass->name, "java/security/cert/Certificate") == 0))
    return jc_sign_cert_toString(o);
  if (g_string && obj->klass == g_string) return o;
  if (is_boxed(obj->klass)) return box_to_string(obj);
  if (strcmp(obj->klass->name, "java/time/temporal/ChronoUnit") == 0) return jc_chronounit_toString(o);
  if (strcmp(obj->klass->name, "jc/NameImpl") == 0 ||
      strcmp(obj->klass->name, "jc/TypeMirrorImpl") == 0 ||
      strcmp(obj->klass->name, "jc/CompletionImpl") == 0) {
    int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
    if (s) return s;
    return jc_string_from_utf8("", 0);
  }
  if (strcmp(obj->klass->name, "jc/DocTreeImpl") == 0 ||
      strcmp(obj->klass->name, "jc/DocCommentTreeImpl") == 0)
    return jc_doc_tree_toString(o);
  if (strcmp(obj->klass->name, "jc/ElementImpl") == 0) {
    int64_t s = *(int64_t *)((char *)(intptr_t)o + 16);
    if (!s) s = *(int64_t *)((char *)(intptr_t)o + 8);
    if (s) return s;
    return jc_string_from_utf8("", 0);
  }
  if (strcmp(obj->klass->name, "javax/lang/model/element/Modifier") == 0) {
    static const char *mnames[] = {"public", "protected", "private", "abstract",
      "static", "final", "transient", "volatile", "synchronized", "native",
      "strictfp", "default", "sealed", "non-sealed"};
    int32_t ord = jc_enum_ordinal(o);
    const char *s = (ord >= 0 && ord < 14) ? mnames[ord] : "";
    return jc_string_from_utf8(s, (int32_t)strlen(s));
  }
  if (strcmp(obj->klass->name, "java/lang/management/MemoryType") == 0) return jc_mgmt_memory_type_toString(o);
  if (strcmp(obj->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
      strcmp(obj->klass->name, "javax/management/openmbean/CompositeType") == 0) return jc_mgmt_opentype_toString(o);
  if (strcmp(obj->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0) return jc_mgmt_cd_toString(o);
  if (strcmp(obj->klass->name, "com/sun/management/GcInfo") == 0) return jc_mgmt_gcinfo_toString(o);
  if (strcmp(obj->klass->name, "java/lang/management/LockInfo") == 0 ||
      strcmp(obj->klass->name, "java/lang/management/MonitorInfo") == 0) return jc_mgmt_lock_toString(o);
  if (strcmp(obj->klass->name, "javax/management/ObjectName") == 0) return jc_jmx_objname_toString(o);
  if (strcmp(obj->klass->name, "javax/management/ObjectInstance") == 0) return jc_jmx_objectinstance_toString(o);
  if (strcmp(obj->klass->name, "javax/management/Attribute") == 0) return jc_jmx_attribute_toString(o);
  if (strcmp(obj->klass->name, "javax/management/Notification") == 0 || strcmp(obj->klass->name, "javax/management/AttributeChangeNotification") == 0) return jc_jmx_notif_toString(o);
  if (strcmp(obj->klass->name, "javax/management/ImmutableDescriptor") == 0 || strcmp(obj->klass->name, "javax/management/DescriptorSupport") == 0) return jc_jmx_desc_toString(o);
  if (strcmp(obj->klass->name, "javax/management/MBeanInfo") == 0) return jc_jmx_mbeaninfo_toString(o);
  if (strcmp(obj->klass->name, "java/lang/management/MemoryUsage") == 0) return jc_mgmt_memusage_toString(o);
  if (strcmp(obj->klass->name, "java/lang/management/ThreadInfo") == 0) return jc_mgmt_ti_toString(o);
  if (strcmp(obj->klass->name, "javax/management/remote/JMXServiceURL") == 0) return jc_jmx_jmxurl_toString(o);
  if (strcmp(obj->klass->name, "javax/management/remote/rmi/RMIConnector") == 0) return jc_jmx_connector_toString(o);
  if (strcmp(obj->klass->name, "java/util/prefs/Preferences") == 0 ||
      strcmp(obj->klass->name, "java/util/prefs/AbstractPreferences") == 0)
    return jc_prefs_toString(o);
  if (strcmp(obj->klass->name, "java/util/EventObject") == 0) return jc_evt_toString(o);
  if (strcmp(obj->klass->name, "java/lang/ProcessBuilder$Redirect") == 0) return jc_process_redirect_toString(o);
  if (strcmp(obj->klass->name, "javax/smartcardio/TerminalFactory") == 0) {
    extern int64_t jc_sc_factory_toString(int64_t);
    return jc_sc_factory_toString(o);
  }
  if (strcmp(obj->klass->name, "javax/smartcardio/ATR") == 0) {
    extern int64_t jc_sc_atr_toString(int64_t);
    return jc_sc_atr_toString(o);
  }
  if (strcmp(obj->klass->name, "javax/smartcardio/CommandAPDU") == 0) {
    extern int64_t jc_sc_cmd_toString(int64_t);
    return jc_sc_cmd_toString(o);
  }
  if (strcmp(obj->klass->name, "javax/smartcardio/ResponseAPDU") == 0) {
    extern int64_t jc_sc_rsp_toString(int64_t);
    return jc_sc_rsp_toString(o);
  }
  if (strcmp(obj->klass->name, "javax/smartcardio/CardPermission") == 0) {
    extern int64_t jc_sc_perm_toString(int64_t);
    return jc_sc_perm_toString(o);
  }
  if (strcmp(obj->klass->name, "com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams") == 0) {
    extern int64_t jc_sctp_ims_toString(int64_t);
    return jc_sctp_ims_toString(o);
  }
  if (strcmp(obj->klass->name, "java/lang/Process") == 0) return jc_process_toString(o);
  if (strcmp(obj->klass->name, "java/lang/ProcessHandleImpl") == 0) return jc_process_handle_toString(o);
  if (strcmp(obj->klass->name, "java/time/temporal/ChronoField") == 0) return jc_chronofield_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/TimeUnit") == 0) return jc_timeunit_toString(o);
  if (obj->klass != NULL && obj->klass->name != NULL &&
      strcmp(obj->klass->name, "javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag") == 0)
    return jc_security_loginflag_str(o);
  if (g_enum && class_hierarchy_has(obj->klass, "java/lang/Enum")) {
    int32_t overridden = 0;
    for (jc_class *c = obj->klass; c != NULL; c = c->super) {
      if (jc_reflect_has_instance_method(c, "toString")) { overridden = 1; break; }
    }
    if (!overridden) return jc_enum_name(o);
  }
  if (strcmp(obj->klass->name, "java/math/BigInteger") == 0) return jc_big_to_string_of(o);
  if (strcmp(obj->klass->name, "java/math/BigDecimal") == 0) return jc_bigdec_to_string_of(o);
  if (strcmp(obj->klass->name, "java/math/MathContext") == 0) return jc_mathcontext_toString(o);
  if (strcmp(obj->klass->name, "java/math/RoundingMode") == 0) return jc_roundingmode_name(o);
  if (strcmp(obj->klass->name, "java/lang/StringBuilder") == 0 ||
      strcmp(obj->klass->name, "java/lang/StringBuffer") == 0) return jc_sb_to_string_of(o);
  if (strcmp(obj->klass->name, "java/util/StringJoiner") == 0) return jc_sj_toString(o);
  if (strcmp(obj->klass->name, "java/util/UUID") == 0) return jc_uuid_toString(o);
  if (strcmp(obj->klass->name, "java/util/Stack") == 0) return jc_list_to_string(o);
  if (strcmp(obj->klass->name, "java/util/logging/Level") == 0) return jc_level_toString(o);
  if (strcmp(obj->klass->name, "java/util/logging/Logger") == 0) return jc_logger_toString(o);
  if (strcmp(obj->klass->name, "java/io/StringWriter") == 0) return jc_writer_to_string_of(o);
  if (strncmp(obj->klass->name, "jc/Anno$", 8) == 0) return jc_anno_toString(o);
  if (strcmp(obj->klass->name, "java/lang/Module") == 0) return jc_module_toString(o);
  if (strcmp(obj->klass->name, "java/lang/ModuleLayer") == 0) return jc_layer_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor") == 0) return jc_md_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor$Requires") == 0) return jc_mdr_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor$Exports") == 0) return jc_mde_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor$Opens") == 0) return jc_mdo_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor$Provides") == 0) return jc_mdp_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleDescriptor$Version") == 0) return jc_mdver_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/Configuration") == 0) return jc_config_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ResolvedModule") == 0) return jc_rm_toString(o);
  if (strcmp(obj->klass->name, "java/lang/module/ModuleReference") == 0) return jc_mref_toString(o);
  if (strcmp(obj->klass->name, "java/lang/reflect/RecordComponent") == 0)
    return jc_reflect_record_component_toString(o);
  if (strcmp(obj->klass->name, "java/lang/reflect/Parameter") == 0)
    return jc_reflect_parameter_toString(o);
  if (strcmp(obj->klass->name, "jc/ParameterizedTypeImpl") == 0 ||
      strcmp(obj->klass->name, "jc/GenericArrayTypeImpl") == 0 ||
      strcmp(obj->klass->name, "jc/WildcardTypeImpl") == 0 ||
      strcmp(obj->klass->name, "jc/TypeVariableImpl") == 0) return jc_type_toString(o);
  int32_t wk = wrapper_kind(o);
  if (wk != JC_WRAP_NONE) {
    if (wk == JC_WRAP_UNMOD_MAP || wk == JC_WRAP_SYNC_MAP) return jc_map_to_string(o);
    return jc_coll_to_string(o);
  }
  if (strcmp(obj->klass->name, "java/util/ArrayList") == 0 ||
      strcmp(obj->klass->name, "java/util/LinkedList") == 0 ||
      strcmp(obj->klass->name, "java/util/ArrayDeque") == 0) return jc_list_to_string(o);
  if (strcmp(obj->klass->name, "java/util/HashMap") == 0 ||
      strcmp(obj->klass->name, "java/util/LinkedHashMap") == 0 ||
      strcmp(obj->klass->name, "java/util/IdentityHashMap") == 0 ||
      strcmp(obj->klass->name, "java/util/WeakHashMap") == 0 ||
      strcmp(obj->klass->name, "java/util/EnumMap") == 0) return jc_map_to_string(o);
  if (strcmp(obj->klass->name, "java/util/Set") == 0 ||
      strcmp(obj->klass->name, "java/util/HashSet") == 0 ||
      strcmp(obj->klass->name, "java/util/LinkedHashSet") == 0 ||
      strcmp(obj->klass->name, "java/util/EnumSet") == 0) return jc_set_to_string(o);
  if (strcmp(obj->klass->name, "java/util/TreeMap") == 0) return jc_map_to_string(o);
  if (strcmp(obj->klass->name, "java/util/TreeSet") == 0) return jc_treeset_to_string(o);
  if (strcmp(obj->klass->name, "java/util/BitSet") == 0) return jc_bitset_toString(o);
  if (strcmp(obj->klass->name, "java/util/AbstractMap$SimpleEntry") == 0 ||
      strcmp(obj->klass->name, "java/util/AbstractMap$SimpleImmutableEntry") == 0)
    return jc_simpleentry_toString(o);
  if (strcmp(obj->klass->name, "java/util/Map$Entry") == 0) {
    JcEntry *e = entry_of(o);
    int64_t sb = jc_sb_new();
    jc_sb_append_obj(sb, e->key);
    jc_sb_append_char(sb, '=');
    jc_sb_append_obj(sb, e->value);
    return jc_sb_to_string(sb);
  }
  if (strcmp(obj->klass->name, "java/util/PriorityQueue") == 0) return jc_pq_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/CopyOnWriteArrayList") == 0) return jc_cow_list_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/CopyOnWriteArraySet") == 0) return jc_cow_set_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/ConcurrentSkipListMap") == 0) return jc_skipmap_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/ConcurrentSkipListSet") == 0) return jc_skipset_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/LinkedTransferQueue") == 0) return jc_ltq_to_string(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/DelayQueue") == 0) return jc_delay_to_string(o);
  if (strcmp(obj->klass->name, "java/nio/charset/Charset") == 0) return jc_charset_name(o);
  if (strcmp(obj->klass->name, "java/nio/charset/CodingErrorAction") == 0) return jc_coding_action_toString(o);
  if (strcmp(obj->klass->name, "java/nio/charset/CoderResult") == 0) return jc_coder_result_toString(o);
  if (strcmp(obj->klass->name, "java/nio/CharBuffer") == 0) return jc_cb_toString(o);
  if (!jc_reflect_has_instance_method(obj->klass, "toString")) {
    if (class_hierarchy_has(obj->klass, "java/util/LinkedHashMap") ||
        class_hierarchy_has(obj->klass, "java/util/HashMap") ||
        class_hierarchy_has(obj->klass, "java/util/IdentityHashMap") ||
        class_hierarchy_has(obj->klass, "java/util/WeakHashMap") ||
        class_hierarchy_has(obj->klass, "java/util/EnumMap") ||
        class_hierarchy_has(obj->klass, "java/util/TreeMap")) return jc_map_to_string(o);
    if (class_hierarchy_has(obj->klass, "java/util/ArrayList") ||
        class_hierarchy_has(obj->klass, "java/util/LinkedList") ||
        class_hierarchy_has(obj->klass, "java/util/ArrayDeque")) return jc_list_to_string(o);
    if (class_hierarchy_has(obj->klass, "java/util/EnumSet")) return jc_set_to_string(o);
  }
  if (strcmp(obj->klass->name, "java/util/Optional") == 0) return jc_optional_toString(o);
  if (strcmp(obj->klass->name, "java/sql/Date") == 0) return jc_sqldate_toString(o);
  if (strcmp(obj->klass->name, "java/sql/Time") == 0) return jc_sqltime_toString(o);
  if (strcmp(obj->klass->name, "java/sql/Timestamp") == 0) return jc_sqlts_toString(o);
  if (strcmp(obj->klass->name, "java/util/OptionalInt") == 0) return jc_optint_toString(o);
  if (strcmp(obj->klass->name, "java/util/OptionalLong") == 0) return jc_optlong_toString(o);
  if (strcmp(obj->klass->name, "java/util/OptionalDouble") == 0) return jc_optdouble_toString(o);
  if (strcmp(obj->klass->name, "java/util/IntSummaryStatistics") == 0) return jc_intstats_toString(o);
  if (strcmp(obj->klass->name, "java/util/LongSummaryStatistics") == 0) return jc_longstats_toString(o);
  if (strcmp(obj->klass->name, "java/util/DoubleSummaryStatistics") == 0) return jc_doublestats_toString(o);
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
  if (strcmp(obj->klass->name, "java/nio/file/Path") == 0 ||
      strcmp(obj->klass->name, "jdk/nio/zipfs/ZipPath") == 0) return jc_path_toString(o);
  if (strcmp(obj->klass->name, "jdk/nio/zipfs/ZipFileSystem") == 0) return jc_zipfs_fs_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/AtomicInteger") == 0) return jc_atomic_int_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/AtomicLong") == 0) return jc_atomic_long_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/AtomicIntegerArray") == 0) return jc_aarray_toString(o, 0);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/AtomicLongArray") == 0) return jc_aarray_toString(o, 1);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/AtomicReferenceArray") == 0) return jc_aarray_toString(o, 2);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/LongAdder") == 0) return jc_longadder_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/DoubleAdder") == 0) return jc_doubleadder_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/LongAccumulator") == 0) return jc_longaccum_toString(o);
  if (strcmp(obj->klass->name, "java/util/concurrent/atomic/DoubleAccumulator") == 0) return jc_doubleaccum_toString(o);
  if (strcmp(obj->klass->name, "java/nio/file/attribute/FileTime") == 0) return jc_filetime_toString(o);
  if (strcmp(obj->klass->name, "java/nio/file/attribute/UserPrincipal") == 0 ||
      strcmp(obj->klass->name, "java/nio/file/attribute/GroupPrincipal") == 0) return jc_principal_toString(o);
  if (strcmp(obj->klass->name, "java/net/URL") == 0) return jc_url_toString(o);
  if (strcmp(obj->klass->name, "java/net/URI") == 0) return jc_uri_toString(o);
  if (strcmp(obj->klass->name, "java/net/InetAddress") == 0 ||
      strcmp(obj->klass->name, "java/net/Inet4Address") == 0 ||
      strcmp(obj->klass->name, "java/net/Inet6Address") == 0) return jc_inet_toString(o);
  if (strcmp(obj->klass->name, "java/net/Proxy") == 0) return jc_proxy_toString(o);
  if (strcmp(obj->klass->name, "java/net/InetSocketAddress") == 0) return jc_isaddr_toString(o);
  if (strcmp(obj->klass->name, "java/net/HttpCookie") == 0) return jc_httpcookie_toString(o);
  if (strcmp(obj->klass->name, "java/io/ObjectStreamClass") == 0) return jc_ser_class_toString(o);
  if (strcmp(obj->klass->name, "java/io/ObjectStreamField") == 0) return jc_ser_field_toString(o);
  if (strcmp(obj->klass->name, "java/net/NetworkInterface") == 0) return jc_ni_toString(o);
  if (strcmp(obj->klass->name, "java/net/InterfaceAddress") == 0) return jc_ifaddr_toString(o);
  if (strcmp(obj->klass->name, "java/net/UnixDomainSocketAddress") == 0) return jc_unixaddr_toString(o);
  if (strcmp(obj->klass->name, "java/net/StdSocketOption") == 0) return jc_sockopt_name(o);
  if (class_hierarchy_has(obj->klass, "java/util/logging/Level")) return jc_level_toString(o);
  if (strcmp(obj->klass->name, "java/time/Month") == 0) return jc_month_name(o);
  if (strcmp(obj->klass->name, "java/time/DayOfWeek") == 0) return jc_dow_name(o);
  if (strcmp(obj->klass->name, "java/util/Locale") == 0) return jc_locale_toString(o);
  if (strcmp(obj->klass->name, "java/util/Locale$Builder") == 0) return jc_locale_builder_toString(o);
  if (strcmp(obj->klass->name, "java/util/Currency") == 0) return jc_currency_toString(o);
  if (class_hierarchy_has(obj->klass, "java/text/ParsePosition")) return jc_parsepos_toString(o);
  if (class_hierarchy_has(obj->klass, "java/text/FieldPosition")) return jc_fieldpos_toString(o);
  if (class_hierarchy_has(obj->klass, "java/text/AttributedCharacterIterator$Attribute")) return jc_attr_toString(o);
  if (strcmp(obj->klass->name, "java/util/Calendar") == 0 ||
      strcmp(obj->klass->name, "java/util/GregorianCalendar") == 0) return jc_calendar_toString(o);
  if (strcmp(obj->klass->name, "java/util/TimeZone") == 0) return jc_timezone_getID(o);
  if (class_hierarchy_has(obj->klass, "java/lang/Throwable")) {
    if (obj->klass->vtable_len == 0 || obj->klass->vtable == NULL ||
        obj->klass->vtable[0] == NULL) {
      return jc_throwable_to_string(o);
    }
  }
  int64_t invoke_str = jc_invoke_object_toString(o);
  if (invoke_str != 0) return invoke_str;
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
  if (jc_is_class_object(o)) {
    jc_class *ck = jc_class_for_name("java/lang/Class");
    return ck == NULL ? 0 : (int64_t)(intptr_t)ck;
  }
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

static int32_t class_hierarchy_has(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->name != NULL && strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

static int32_t is_arraydeque(int64_t o) {
  if (o == 0) return 0;
  return class_hierarchy_has(jc_class_of(o), "java/util/ArrayDeque");
}

static void list_check_null(int64_t li, int64_t v) {
  if (v == 0 && is_arraydeque(li)) jc_throw_null();
}

void jc_list_init(int64_t li) {
  if (li == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)li;
  l->size = 0;
  l->cap = 0;
  l->elems = NULL;
}

void jc_list_init_cap(int64_t li, int32_t cap) {
  if (cap < 0 && !is_arraydeque(li)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
  }
  jc_list_init(li);
  if (cap > 0) list_grow((jc_list *)(intptr_t)li, cap);
}

void jc_list_init_coll(int64_t li, int64_t coll) {
  if (coll == 0) jc_throw_null();
  jc_list_init(li);
  jc_list *src = (jc_list *)(intptr_t)coll_to_list(coll);
  for (int32_t i = 0; i < src->size; i++) jc_list_add(li, src->elems[i]);
}

void jc_list_ensure(int64_t li, int32_t cap) {
  if (li == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)li;
  if (cap > l->cap) list_grow(l, cap - l->size);
}

int32_t jc_list_addAll(int64_t li, int64_t other) {
  if (is_cow_list_obj(li)) return jc_cow_list_addAll(li, other);
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int32_t r = jc_list_addAll(target, other);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0 || other == 0) jc_throw_null();
  if (is_arraydeque(li)) {
    jc_list *src0 = (jc_list *)(intptr_t)coll_to_list(other);
    for (int32_t i = 0; i < src0->size; i++) list_check_null(li, src0->elems[i]);
  }
  jc_list *src = (jc_list *)(intptr_t)coll_to_list(other);
  jc_list *dst = (jc_list *)(intptr_t)li;
  int32_t changed = src->size > 0 ? 1 : 0;
  if (src->size > 0) {
    list_grow(dst, src->size);
    memcpy(dst->elems + dst->size, src->elems, sizeof(int64_t) * (size_t)src->size);
    dst->size += src->size;
  }
  if (locked) wrapper_exit(li);
  return changed;
}

int32_t jc_list_add(int64_t li, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int32_t r = jc_list_add(target, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_add(li, v);
  list_check_null(li, v);
  jc_list *l = (jc_list *)(intptr_t)li;
  list_grow(l, 1);
  l->elems[l->size++] = v;
  if (locked) wrapper_exit(li);
  return 1;
}

int32_t jc_list_size(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int32_t r = jc_list_size(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_size(li);
  int32_t r = ((jc_list *)(intptr_t)li)->size;
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_get(int64_t li, int32_t i) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_get(target, i);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_get(li, i);
  jc_list *l = (jc_list *)(intptr_t)li;
  if (i < 0 || i >= l->size) jc_throw_aioobe();
  int64_t r = l->elems[i];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_to_array(int64_t li, int64_t arr) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_to_array(target, arr);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0) jc_throw_null();
  if (is_cow_list_obj(li)) return jc_cow_list_to_array(li, arr);
  jc_list *l = (jc_list *)(intptr_t)li;
  int64_t result;
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    if (a->length >= l->size) {
      memcpy(a->data, l->elems, sizeof(int64_t) * (size_t)l->size);
      if (a->length > l->size) ((int64_t *)a->data)[l->size] = 0;
      result = arr;
      if (locked) wrapper_exit(li);
      return result;
    }
  }
  jc_class *k = arr != 0 ? ((jc_array *)(intptr_t)arr)->klass : jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(k, l->size, 8);
  memcpy(a->data, l->elems, sizeof(int64_t) * (size_t)l->size);
  result = (int64_t)(intptr_t)a;
  if (locked) wrapper_exit(li);
  return result;
}

/* ---------------------------------------------------------------- maps */

static int32_t is_tree_map(int64_t o);
int64_t jc_tree_put(int64_t o, int64_t k, int64_t v);
static void map_index_rebuild(jc_map *m);

static int32_t key_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (jc_is_class_ptr(a) || jc_is_class_ptr(b)) return 0;
  jc_object *x = (jc_object *)(intptr_t)a;
  jc_object *y = (jc_object *)(intptr_t)b;
  if (x->klass == g_string && y->klass == g_string) return jc_str_equals(a, b);
  if (is_boxed(x->klass) && x->klass == y->klass) return jc_box_equals(a, b);
  if (x->klass && y->klass && x->klass->name && y->klass->name) {
    if (strcmp(x->klass->name, "java/lang/StackTraceElement") == 0) return jc_ste_equals(a, b);
    if (is_type_mirror_name(x->klass->name) || is_type_mirror_name(y->klass->name))
      return jc_type_equals(a, b);
    if (strcmp(x->klass->name, "java/math/BigInteger") == 0) return jc_bigint_equals(a, b);
    if (strcmp(x->klass->name, "java/math/BigDecimal") == 0) return jc_bigdec_equals(a, b);
    if (strcmp(x->klass->name, "java/math/MathContext") == 0) return jc_mathcontext_equals(a, b);
    if (strncmp(x->klass->name, "jc/Anno$", 8) == 0) return (int32_t)jc_anno_equals(a, b);
    if (strcmp(x->klass->name, "java/net/InetAddress") == 0 ||
        strcmp(x->klass->name, "java/net/Inet4Address") == 0 ||
        strcmp(x->klass->name, "java/net/Inet6Address") == 0) {
      const char *yn = y->klass->name;
      if (strcmp(yn, "java/net/InetAddress") == 0 ||
          strcmp(yn, "java/net/Inet4Address") == 0 ||
          strcmp(yn, "java/net/Inet6Address") == 0) return jc_inet_equals(a, b);
      return 0;
    }
    if (strcmp(x->klass->name, "java/net/NetworkInterface") == 0) return jc_ni_equals(a, b);
    if (strcmp(x->klass->name, "java/net/UnixDomainSocketAddress") == 0) return jc_unixaddr_equals(a, b);
    if (class_hierarchy_has(x->klass, "java/text/ParsePosition"))
      return class_hierarchy_has(y->klass, "java/text/ParsePosition") ? jc_parsepos_equals(a, b) : 0;
    if (class_hierarchy_has(x->klass, "java/text/FieldPosition"))
      return class_hierarchy_has(y->klass, "java/text/FieldPosition") ? jc_fieldpos_equals(a, b) : 0;
    if (class_hierarchy_has(x->klass, "java/text/AttributedCharacterIterator$Attribute"))
      return class_hierarchy_has(y->klass, "java/text/AttributedCharacterIterator$Attribute") ? jc_attr_equals(a, b) : 0;
    if (strcmp(x->klass->name, "java/util/jar/Attributes$Name") == 0)
      return strcmp(y->klass->name, "java/util/jar/Attributes$Name") == 0 ? jc_jattr_name_equals(a, b) : 0;
    if (strcmp(x->klass->name, "java/util/jar/Attributes") == 0)
      return jc_jattrs_equals(a, b);
    if (strcmp(x->klass->name, "java/util/jar/Manifest") == 0)
      return jc_manifest_equals(a, b);
    if (strcmp(x->klass->name, "javax/management/ObjectName") == 0) return jc_jmx_objname_equals(a, b);
    if ((strcmp(x->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
         strcmp(x->klass->name, "javax/management/openmbean/CompositeType") == 0) &&
        (strcmp(y->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
         strcmp(y->klass->name, "javax/management/openmbean/CompositeType") == 0)) return jc_mgmt_opentype_equals(a, b);
    if (strcmp(x->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0 &&
        strcmp(y->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0) return jc_mgmt_cd_equals(a, b);
    if (strcmp(x->klass->name, "com/sun/management/GcInfo") == 0 &&
        strcmp(y->klass->name, "com/sun/management/GcInfo") == 0) return jc_mgmt_gcinfo_equals(a, b);
  }
  return 0;
}

static uint32_t map_hash(int64_t k) {
  uint32_t h;
  if (k == 0) {
    h = 0;
  } else if (jc_is_class_ptr(k)) {
    h = (uint32_t)((uint64_t)k >> 4);
  } else {
    jc_object *o = (jc_object *)(intptr_t)k;
    if (o->klass == g_string) {
      h = (uint32_t)jc_str_hashCode(k);
    } else if (is_boxed(o->klass)) {
      h = (uint32_t)jc_box_hashCode(k);
    } else if (o->klass && o->klass->name && strcmp(o->klass->name, "javax/management/ObjectName") == 0) {
      h = (uint32_t)jc_jmx_objname_hashCode(k);
    } else if (o->klass && o->klass->name && strcmp(o->klass->name, "java/util/jar/Attributes$Name") == 0) {
      h = (uint32_t)jc_jattr_name_hashCode(k);
    } else if (o->klass && o->klass->name && strcmp(o->klass->name, "java/util/jar/Attributes") == 0) {
      h = (uint32_t)jc_jattrs_hashCode(k);
    } else if (o->klass && o->klass->name && strcmp(o->klass->name, "java/util/jar/Manifest") == 0) {
      h = (uint32_t)jc_manifest_hashCode(k);
    } else if (o->klass && o->klass->name && (strcmp(o->klass->name, "javax/management/openmbean/SimpleType") == 0 ||
               strcmp(o->klass->name, "javax/management/openmbean/CompositeType") == 0 ||
               strcmp(o->klass->name, "javax/management/openmbean/CompositeDataSupport") == 0 ||
               strcmp(o->klass->name, "com/sun/management/GcInfo") == 0)) {
      h = (uint32_t)jc_obj_hashCode(k);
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

static uint32_t map_key_hash(jc_map *m, int64_t k) {
  if (m != NULL && (m->flags & JC_MAP_IDENTITY)) {
    if (k == 0) return 0;
    uint32_t h = (uint32_t)((uint64_t)k >> 4);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
  }
  return map_hash(k);
}

static int32_t map_key_equals(jc_map *m, int64_t a, int64_t b) {
  if (m != NULL && (m->flags & JC_MAP_IDENTITY)) return a == b;
  return key_equals(a, b);
}

static int32_t enum_key_matches(jc_map *m, int64_t k) {
  jc_class *want = (jc_class *)(intptr_t)m->aux;
  if (want == NULL) return 1;
  if (k == 0) return 0;
  for (jc_class *c = jc_class_of(k); c != NULL; c = c->super) {
    if (c == want) return 1;
  }
  return 0;
}

static int32_t enum_key_ordinal(int64_t k) {
  if (k == 0) return 0;
  return ((jc_enum *)(intptr_t)k)->ordinal;
}

static void map_weak_unlink(jc_map *m, int32_t idx) {
  if ((m->flags & JC_MAP_WEAK) == 0 || m->aux == 0) return;
  void **cells = (void **)(intptr_t)m->aux;
  if (cells == NULL || cells[idx] == NULL) return;
#ifndef JC_NO_GC
  GC_unregister_disappearing_link(cells[idx]);
#endif
  cells[idx] = NULL;
}

static void map_weak_purge(jc_map *m) {
  if (m == NULL || (m->flags & JC_MAP_WEAK) == 0 || m->aux == 0) return;
  void **cells = (void **)(intptr_t)m->aux;
  int32_t changed = 0;
  for (int32_t i = 0; i < m->size;) {
    if (m->keys[i] != 0 && (cells[i] == NULL || *(void *volatile *)cells[i] == NULL)) {
      if (cells[i] != NULL) {
#ifndef JC_NO_GC
        GC_unregister_disappearing_link(cells[i]);
#endif
      }
      if (i + 1 < m->size) {
        memmove(m->keys + i, m->keys + i + 1, sizeof(int64_t) * (size_t)(m->size - i - 1));
        memmove(m->vals + i, m->vals + i + 1, sizeof(int64_t) * (size_t)(m->size - i - 1));
        memmove(cells + i, cells + i + 1, sizeof(void *) * (size_t)(m->size - i - 1));
      }
      m->size--;
      changed = 1;
    } else {
      i++;
    }
  }
  if (changed) map_index_rebuild(m);
}

static void map_weak_link(jc_map *m, int32_t idx, int64_t k) {
  if ((m->flags & JC_MAP_WEAK) == 0 || m->aux == 0) return;
  void **cells = (void **)(intptr_t)m->aux;
  if (k == 0) {
    cells[idx] = NULL;
    return;
  }
#ifndef JC_NO_GC
  void **cell = (void **)GC_MALLOC_ATOMIC(sizeof(void *));
  *cell = (void *)(intptr_t)k;
  GC_general_register_disappearing_link(cell, (const void *)(intptr_t)k);
  cells[idx] = cell;
#else
  cells[idx] = NULL;
#endif
}

/* map_index_rebuild recomputes the hash index after an insertion or removal. */
static void map_index_rebuild(jc_map *m) {
  int32_t cap = 16;
  while (cap < (m->size + 1) * 2) cap <<= 1;
  int32_t *idx = (int32_t *)GC_MALLOC_ATOMIC(sizeof(int32_t) * (size_t)cap);
  memset(idx, 0, sizeof(int32_t) * (size_t)cap);
  uint32_t mask = (uint32_t)cap - 1;
  for (int32_t i = 0; i < m->size; i++) {
    uint32_t h = map_key_hash(m, m->keys[i]) & mask;
    while (idx[h] != 0) h = (h + 1) & mask;
    idx[h] = i + 1;
  }
  m->idx = idx;
  m->idxcap = cap;
}

static int32_t map_find(jc_map *m, int64_t k) {
  if (m->idxcap == 0) return -1;
  uint32_t mask = (uint32_t)m->idxcap - 1;
  uint32_t h = map_key_hash(m, k) & mask;
  while (m->idx[h] != 0) {
    int32_t i = m->idx[h] - 1;
    if (map_key_equals(m, m->keys[i], k)) return i;
    h = (h + 1) & mask;
  }
  return -1;
}

static void map_reset(jc_map *m, int32_t flags) {
#ifdef JC_NO_GC
  /* Without a collector, weak keys can never be cleared; keep them strong so
     no-GC cross builds still behave like an ordinary map. */
  flags &= ~JC_MAP_WEAK;
#endif
  m->size = 0;
  m->cap = 0;
  m->keys = NULL;
  m->vals = NULL;
  m->idx = NULL;
  m->idxcap = 0;
  m->flags = flags;
  m->aux = 0;
}

void jc_map_init(int64_t m) {
  if (m == 0) jc_throw_null();
  map_reset((jc_map *)(intptr_t)m, 0);
}

void jc_map_init_cap(int64_t m, int32_t cap) {
  if (m == 0) jc_throw_null();
  if (cap < 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
  map_reset((jc_map *)(intptr_t)m, 0);
}

void jc_map_init_identity(int64_t m, int32_t cap) {
  if (m == 0) jc_throw_null();
  if (cap < 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
  map_reset((jc_map *)(intptr_t)m, JC_MAP_IDENTITY);
}

void jc_map_init_access(int64_t m, int32_t cap, int32_t accessOrder) {
  if (m == 0) jc_throw_null();
  if (cap < 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
  map_reset((jc_map *)(intptr_t)m, accessOrder ? JC_MAP_ACCESS : 0);
}

void jc_map_init_weak(int64_t m, int32_t cap) {
  if (m == 0) jc_throw_null();
  if (cap < 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
  map_reset((jc_map *)(intptr_t)m, JC_MAP_WEAK);
}

int64_t jc_map_init_copy(int64_t m, int64_t other, int32_t flags) {
  if (m == 0 || other == 0) jc_throw_null();
  map_reset((jc_map *)(intptr_t)m, flags);
  if ((flags & JC_MAP_ENUM_ORDER) != 0 && other != 0) {
    jc_class *oc = jc_class_of(other);
    if (oc != NULL && strcmp(oc->name, "java/util/EnumMap") == 0) {
      ((jc_map *)(intptr_t)m)->aux = ((jc_map *)(intptr_t)other)->aux;
    }
  }
  int64_t keyset = jc_map_keySet(other);
  int64_t it = jc_set_iterator(keyset);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    jc_map_put(m, k, jc_map_get(other, k));
  }
  return m;
}

void jc_map_init_copy_flags(int64_t m, int64_t other, int32_t flags) {
  (void)jc_map_init_copy(m, other, flags);
}

void jc_map_init_cap_f(int64_t m, int32_t cap, int64_t loadFactor) {
  (void)loadFactor;
  jc_map_init_cap(m, cap);
}

void jc_map_init_identity_f(int64_t m, int32_t cap, int64_t loadFactor) {
  (void)loadFactor;
  jc_map_init_identity(m, cap);
}

void jc_map_init_access_f(int64_t m, int32_t cap, int64_t loadFactor, int32_t accessOrder) {
  (void)loadFactor;
  jc_map_init_access(m, cap, accessOrder);
}

void jc_map_init_weak_f(int64_t m, int32_t cap, int64_t loadFactor) {
  (void)loadFactor;
  jc_map_init_weak(m, cap);
}

static void map_grow(jc_map *m) {
  int32_t cap = m->cap ? m->cap * 2 : 8;
  int64_t *keys;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  void **cells = NULL;
  if (m->flags & JC_MAP_WEAK) {
    keys = (int64_t *)GC_MALLOC_ATOMIC(sizeof(int64_t) * (size_t)cap);
    cells = (void **)GC_MALLOC(sizeof(void *) * (size_t)cap);
    if (m->size && m->aux) {
      memcpy(cells, (void **)(intptr_t)m->aux, sizeof(void *) * (size_t)m->size);
    }
  } else {
    keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  }
  if (m->size) {
    memcpy(keys, m->keys, sizeof(int64_t) * (size_t)m->size);
    memcpy(vals, m->vals, sizeof(int64_t) * (size_t)m->size);
  }
  m->keys = keys;
  m->vals = vals;
  if (m->flags & JC_MAP_WEAK) m->aux = (int64_t)(intptr_t)cells;
  m->cap = cap;
}

static void map_touch(jc_map *m, int32_t i) {
  if ((m->flags & JC_MAP_ACCESS) == 0 || i < 0 || i >= m->size - 1) return;
  int64_t k = m->keys[i], v = m->vals[i];
  if (i + 1 < m->size) {
    memmove(m->keys + i, m->keys + i + 1, sizeof(int64_t) * (size_t)(m->size - i - 1));
    memmove(m->vals + i, m->vals + i + 1, sizeof(int64_t) * (size_t)(m->size - i - 1));
  }
  m->keys[m->size - 1] = k;
  m->vals[m->size - 1] = v;
  map_index_rebuild(m);
}

static void map_remove_index(jc_map *m, int32_t i) {
  map_weak_unlink(m, i);
  m->size--;
  if (i < m->size) {
    memmove(m->keys + i, m->keys + i + 1, sizeof(int64_t) * (size_t)(m->size - i));
    memmove(m->vals + i, m->vals + i + 1, sizeof(int64_t) * (size_t)(m->size - i));
    if (m->flags & JC_MAP_WEAK) {
      void **cells = (void **)(intptr_t)m->aux;
      memmove(cells + i, cells + i + 1, sizeof(void *) * (size_t)(m->size - i));
    }
  }
}

static void map_check_eldest(int64_t mi) {
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->size == 0) return;
  jc_class *k = jc_class_of(mi);
  if (k == NULL || !class_hierarchy_has(k, "java/util/LinkedHashMap")) return;
  int64_t entry = make_entry(mi, 0);
  if (jc_reflect_call_bool_method(k, "removeEldestEntry", mi, entry)) {
    jc_map_remove(mi, m->keys[0]);
  }
}

int64_t jc_map_put(int64_t mi, int64_t k, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_put(mi, k, v);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_put(target, k, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (is_tree_map(mi)) {
    int64_t r = jc_tree_put(mi, k, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->flags & JC_MAP_ENUM_ORDER) {
    if (k == 0) jc_throw_null();
    if (!enum_key_matches(m, k)) {
      jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "wrong enum key type");
    }
  }
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int32_t i = map_find(m, k);
  if (i >= 0) {
    int64_t old = m->vals[i];
    m->vals[i] = v;
    map_touch(m, i);
    if (locked) wrapper_exit(mi);
    return old;
  }
  if (m->size == m->cap) map_grow(m);
  int32_t pos = m->size;
  m->keys[pos] = k;
  m->vals[pos] = v;
  if (m->flags & JC_MAP_ENUM_ORDER) {
    int32_t ord = enum_key_ordinal(k);
    while (pos > 0 && enum_key_ordinal(m->keys[pos - 1]) > ord) {
      m->keys[pos] = m->keys[pos - 1];
      m->vals[pos] = m->vals[pos - 1];
      pos--;
    }
    m->keys[pos] = k;
    m->vals[pos] = v;
  }
  m->size++;
  if (m->flags & JC_MAP_WEAK) map_weak_link(m, pos, k);
  if (m->flags & JC_MAP_ENUM_ORDER) {
    map_index_rebuild(m);
  } else if (m->idxcap == 0 || m->size * 2 > m->idxcap) {
    map_index_rebuild(m);
  } else {
    uint32_t mask = (uint32_t)m->idxcap - 1;
    uint32_t h = map_key_hash(m, k) & mask;
    while (m->idx[h] != 0) h = (h + 1) & mask;
    m->idx[h] = m->size;
  }
  map_check_eldest(mi);
  if (locked) wrapper_exit(mi);
  return 0;
}

void jc_map_put_entry(int64_t mi, int64_t k, int64_t v) {
  (void)jc_map_put(mi, k, v);
}

int64_t jc_map_get(int64_t mi, int64_t k) {
  if (is_skipmap_obj(mi)) return jc_skipmap_get(mi, k);
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int64_t r = jc_map_get(target, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (is_tree_map(mi)) {
    int64_t r = jc_tree_get(mi, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if ((m->flags & JC_MAP_ENUM_ORDER) && (k == 0 || !enum_key_matches(m, k))) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int32_t i = map_find(m, k);
  int64_t r = i >= 0 ? m->vals[i] : 0;
  if (i >= 0) map_touch(m, i);
  if (locked) wrapper_exit(mi);
  return r;
}

int32_t jc_map_contains(int64_t mi, int64_t k) {
  if (is_skipmap_obj(mi)) return jc_skipmap_contains(mi, k);
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int32_t r = jc_map_contains(target, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (is_tree_map(mi)) {
    int32_t r = jc_tree_contains(mi, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if ((m->flags & JC_MAP_ENUM_ORDER) && (k == 0 || !enum_key_matches(m, k))) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int32_t r = map_find(m, k) >= 0 ? 1 : 0;
  if (locked) wrapper_exit(mi);
  return r;
}

int64_t jc_map_remove(int64_t mi, int64_t k) {
  if (is_skipmap_obj(mi)) return jc_skipmap_remove(mi, k);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_remove(target, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (is_tree_map(mi)) {
    int64_t r = jc_tree_remove(mi, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if ((m->flags & JC_MAP_ENUM_ORDER) && (k == 0 || !enum_key_matches(m, k))) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int32_t i = map_find(m, k);
  if (i < 0) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  int64_t old = m->vals[i];
  map_remove_index(m, i);
  if (m->size * 4 < m->idxcap && m->idxcap > 16) {
    map_index_rebuild(m);
  } else if (m->idxcap > 0) {
    memset(m->idx, 0, sizeof(int32_t) * (size_t)m->idxcap);
    uint32_t mask = (uint32_t)m->idxcap - 1;
    for (int32_t j = 0; j < m->size; j++) {
      uint32_t h = map_key_hash(m, m->keys[j]) & mask;
      while (m->idx[h] != 0) h = (h + 1) & mask;
      m->idx[h] = j + 1;
    }
  }
  if (locked) wrapper_exit(mi);
  return old;
}

int32_t jc_map_size(int64_t mi) {
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int32_t r = jc_map_size(target);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) return jc_skipmap_size(mi);
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int32_t r = m->size;
  if (locked) wrapper_exit(mi);
  return r;
}

void jc_map_clear(int64_t mi) {
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    jc_map_clear(target);
    if (locked) wrapper_exit(mi);
    return;
  }
  if (mi == 0) jc_throw_null();
  if (is_skipmap_obj(mi)) { jc_skipmap_clear(mi); return; }
  if (is_tree_map(mi)) {
    jc_tree_clear(mi);
    if (locked) wrapper_exit(mi);
    return;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->flags & JC_MAP_WEAK) {
    void **cells = (void **)(intptr_t)m->aux;
    if (cells != NULL) {
      for (int32_t i = 0; i < m->size; i++) {
        if (cells[i] != NULL) {
#ifndef JC_NO_GC
          GC_unregister_disappearing_link(cells[i]);
#endif
        }
      }
    }
  }
  m->size = 0;
  if (m->idxcap > 0) memset(m->idx, 0, sizeof(int32_t) * (size_t)m->idxcap);
  if (locked) wrapper_exit(mi);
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

int64_t jc_enum_getDeclaringClass(int64_t e) {
  if (e == 0) jc_throw_null();
  jc_class *k = jc_class_of(e);
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (jc_class_isEnum((int64_t)(intptr_t)c)) return (int64_t)(intptr_t)c;
  }
  return (int64_t)(intptr_t)k;
}

/* ---------------------------------------------------------------- chars */

int32_t jc_false(void) { return 0; }
int32_t jc_true(void) { return 1; }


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
    if (!jc_char_isWhitespace((int32_t)str->chars[i])) return 0;
  }
  return 1;
}

static int32_t is_space_char(uint32_t c) {
  return jc_char_isWhitespace((int32_t)c);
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
    char msg[64];
    snprintf(msg, sizeof msg, "count is negative: %d", n);
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  if (str->length > 0 && (int64_t)str->length * (int64_t)n > 2147483639LL) {
    jc_throw_class(g_oom != NULL ? g_oom : jc_class_for_name("java/lang/OutOfMemoryError"),
                   "Required length exceeds implementation limit");
  }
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


/* ---------------------------------------------------------------- boxes */

int64_t jc_box(jc_class *k, int64_t v) {
  v = boxed_normalize(k, v);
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
  jc_object *obj = (jc_object *)(intptr_t)o;
  v = boxed_normalize(obj->klass, v);
  memcpy((char *)obj + 8, &v, 8);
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
  if (obj->klass == g_byte) return (int32_t)(int8_t)v;
  if (obj->klass == g_short) return (int32_t)(int16_t)v;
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
  throwable_capture((int64_t)(intptr_t)t);
  jc_throw((int64_t)(intptr_t)t);
}

void jc_throw_null(void) { jc_throw_class(g_npe, "null"); }
void jc_throw_null_msg(const char *msg) {
  if (msg == NULL || msg[0] == 0) {
    jc_throw_null();
    return;
  }
  jc_throw_class(g_npe, msg);
}
void jc_throw_aioobe(void) { jc_throw_class(g_aioobe, "Index out of bounds"); }
void jc_throw_sioobe(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/StringIndexOutOfBoundsException");
  if (k == NULL) k = jc_class_for_name("java/lang/IndexOutOfBoundsException");
  if (k == NULL) k = g_aioobe;
  jc_throw_class(k, msg);
}
void jc_throw_arith(void) { jc_throw_class(g_arith, "/ by zero"); }
void jc_throw_classcast(void) { jc_throw_class(g_cce, "class cast"); }
void jc_throw_negarr(int32_t len) {
  char buf[32];
  snprintf(buf, sizeof buf, "%d", len);
  jc_throw_class(g_negarr, buf);
}

static void print_class_name(FILE *f, jc_class *k) {
  const char *n = k ? k->name : "?";
  for (; *n; n++) fputc(*n == '/' ? '.' : *n, f);
}

static void print_throwable_at(int64_t obj, const char *indent, const char *prefix, int depth);

static void print_raw_trace(int64_t p, const char *indent) {
  jc_raw_trace *rt = (jc_raw_trace *)(intptr_t)p;
  for (int32_t i = 0; i < rt->count; i++) {
    jc_raw_trace_frame *fr = &rt->frames[i];
    fputs(indent, stderr);
    fputs("\tat ", stderr);
    for (const char *c = fr->cls; c != NULL && *c; c++)
      fputc(*c == '/' ? '.' : *c, stderr);
    fputc('.', stderr);
    fputs(fr->method ? fr->method : "?", stderr);
    fputc('(', stderr);
    fputs(fr->file && fr->file[0] ? fr->file : "Unknown Source", stderr);
    if (fr->line > 0) fprintf(stderr, ":%d", fr->line);
    fputs(")\n", stderr);
  }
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
  if (t->stack_trace) {
    if (is_raw_trace(t->stack_trace)) {
      print_raw_trace(t->stack_trace, "");
    } else {
      jc_array *frames = (jc_array *)(intptr_t)t->stack_trace;
      for (int32_t i = 0; i < frames->length; i++) {
        int64_t e = *(int64_t *)(frames->data + (size_t)i * 8);
        int64_t s = jc_ste_toString(e);
        jc_string *ss = (jc_string *)(intptr_t)s;
        fputs("\tat ", stderr);
        if (ss != NULL) print_utf8(stderr, ss->chars, ss->length);
        fputc('\n', stderr);
      }
    }
  }
  jc_array *sup = (jc_array *)(intptr_t)t->suppressed;
  if (sup) {
    for (int32_t i = 0; i < sup->length; i++) {
      int64_t s = *(int64_t *)(sup->data + (size_t)i * 8);
      if (s != 0) print_throwable_at(s, "\t", "Suppressed: ", 1);
    }
  }
  if (t->cause) print_throwable_at((int64_t)(intptr_t)t->cause, "", "Caused by: ", 1);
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
  if (obj == 0) {
    obj = (int64_t)(intptr_t)jc_alloc(g_npe);
    throwable_capture(obj);
  }
  if (obj != 0 && g_throwable != NULL && jc_instanceof(obj, g_throwable)) {
    jc_throwable *th = (jc_throwable *)(intptr_t)obj;
    if (th->stack_trace == 0) throwable_capture(obj);
  }
  g_pending = obj;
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
  tls_throwing_oom = 0;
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
  free(f);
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
  free(f);
  return jc_take_pending();
}

/* jc_try_call* return the function's value, or 0 when it threw; the pending
 * exception is cleared so a failed parent lookup can fall through. */
int64_t jc_try_call1(void *fn, int64_t a) {
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int64_t r = ((int64_t (*)(int64_t))fn)(a);
    jc_frame_pop();
    return r;
  }
  jc_take_pending();
  return 0;
}

int64_t jc_try_call2(void *fn, int64_t a, int64_t b) {
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int64_t r = ((int64_t (*)(int64_t, int64_t))fn)(a, b);
    jc_frame_pop();
    return r;
  }
  jc_take_pending();
  return 0;
}

int64_t jc_try_call3(void *fn, int64_t a, int64_t b, int64_t c) {
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int64_t r = ((int64_t (*)(int64_t, int64_t, int64_t))fn)(a, b, c);
    jc_frame_pop();
    return r;
  }
  jc_take_pending();
  return 0;
}

/* Invoke a compiled Java method (uniform i64 parameter convention) while
 * catching any Java exception into *exc. Used by JNI upcalls so exceptions
 * stay pending in the native thread instead of longjmping across C frames. */
int32_t jc_try_invoke3(void *fn, int64_t a, int64_t b, int64_t c, int64_t *out) {
  if (out != NULL) *out = 0;
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(frame->env) == 0) {
    int64_t (*f)(int64_t, int64_t, int64_t) = (int64_t (*)(int64_t, int64_t, int64_t))fn;
    int64_t r = f(a, b, c);
    jc_frame_pop();
    if (out != NULL) *out = r;
    return 0;
  }
  free(frame);
  int64_t exc = jc_take_pending();
  if (out != NULL) *out = exc;
  return 1;
}

int32_t jc_call_caught4(void *fn, int64_t a, int64_t b, int64_t c, int64_t d, int64_t *out) {
  if (out != NULL) *out = 0;
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(frame->env) == 0) {
    int64_t (*f)(int64_t, int64_t, int64_t, int64_t) =
        (int64_t (*)(int64_t, int64_t, int64_t, int64_t))fn;
    int64_t r = f(a, b, c, d);
    jc_frame_pop();
    if (out != NULL) *out = r;
    return 0;
  }
  free(frame);
  int64_t exc = jc_take_pending();
  if (out != NULL) *out = exc;
  return 1;
}

/* Invoke an arbitrary C callback while catching any pending Java exception. */
int32_t jc_catch_java_call(void *fn, void *ctx, int64_t *out, int64_t *exc) {
  if (out != NULL) *out = 0;
  if (exc != NULL) *exc = 0;
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(frame->env) == 0) {
    int64_t r = ((int64_t (*)(void *))fn)(ctx);
    jc_frame_pop();
    if (out != NULL) *out = r;
    return 0;
  }
  free(frame);
  if (exc != NULL) *exc = jc_take_pending();
  return 1;
}

int32_t jc_call_with_loader_caught(jc_class *ctx, void *fn, const int64_t *argv, int32_t n, int64_t *exc) {
  if (exc != NULL) *exc = 0;
  int64_t a[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  for (int32_t i = 0; i < n && i < 8; i++) a[i] = argv[i];
  int64_t prev_loader = jc_class_set_active(ctx);
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(frame->env) == 0) {
    int64_t (*f)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t) =
        (int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t))fn;
    int64_t r = f(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    jc_frame_pop();
    jc_method_leave(prev_loader);
    if (exc != NULL) *exc = r;
    return 0;
  }
  free(frame);
  int64_t pending = jc_take_pending();
  jc_method_leave(prev_loader);
  if (exc != NULL) *exc = pending;
  return 1;
}

int64_t jc_call_with_loader(jc_class *ctx, void *fn, const int64_t *argv, int32_t n) {
  int64_t a[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  for (int32_t i = 0; i < n && i < 8; i++) a[i] = argv[i];
  int64_t prev_loader = jc_class_set_active(ctx);
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(frame->env) == 0) {
    int64_t (*f)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t) =
        (int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t))fn;
    int64_t r = f(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    jc_frame_pop();
    jc_method_leave(prev_loader);
    return r;
  }
  free(frame);
  int64_t exc = jc_take_pending();
  jc_method_leave(prev_loader);
  jc_throw(exc);
  return 0;
}

int32_t jc_java_call_caught(void *fn, int32_t nargs, const int64_t *args,
                            int32_t has_ret, int64_t *result, int64_t *exc) {
  if (result != NULL) *result = 0;
  if (exc != NULL) *exc = 0;
  if (fn == NULL) return -1;
  jc_abi_type *types = NULL;
  jc_abi_value *vals = NULL;
  if (nargs > 0) {
    if (args == NULL) return -1;
    types = (jc_abi_type *)malloc(sizeof(jc_abi_type) * (size_t)nargs);
    vals = (jc_abi_value *)malloc(sizeof(jc_abi_value) * (size_t)nargs);
    if (types == NULL || vals == NULL) {
      free(types);
      free(vals);
      return -1;
    }
    for (int32_t i = 0; i < nargs; i++) {
      types[i] = jc_abi_scalar(JC_ABI_I64);
      vals[i].data = &args[i];
      vals[i].size = sizeof(int64_t);
    }
  }
  jc_abi_type rettype = jc_abi_scalar(has_ret ? JC_ABI_I64 : JC_ABI_VOID);
  int64_t out = 0;
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int rc = jc_abi_call(fn, &rettype, types, nargs, -1, vals,
                         has_ret ? (void *)&out : NULL);
    jc_frame_pop();
    free(types);
    free(vals);
    if (rc != 0) return -1;
    if (result != NULL) *result = out;
    return 0;
  }
  free(types);
  free(vals);
  free(f);
  if (exc != NULL) *exc = jc_take_pending();
  return 1;
}

int32_t jc_jni_ensure_class_caught(jc_class *cls, int64_t *exc) {
  if (exc != NULL) *exc = 0;
  if (cls == NULL) return 0;
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    jc_ensure_class(cls);
    jc_frame_pop();
    return 0;
  }
  free(f);
  if (exc != NULL) *exc = jc_take_pending();
  return 1;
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

static jc_init_rec *init_rec_for(jc_class *k) {
  jc_class_meta *meta = jc_class_meta_for(k, 1);
  pthread_mutex_lock(&g_init_table_mu);
  jc_init_rec *rec = meta != NULL ? (jc_init_rec *)meta->init_rec : NULL;
  if (rec == NULL) {
    rec = (jc_init_rec *)GC_MALLOC(sizeof(jc_init_rec));
    memset(rec, 0, sizeof *rec);
    rec->cls = k;
    pthread_mutex_init(&rec->mu, NULL);
    pthread_cond_init(&rec->cv, NULL);
    rec->state = JC_INIT_UNINITIALIZED;
    rec->next = NULL;
    if (meta != NULL) meta->init_rec = rec;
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
  throwable_capture((int64_t)(intptr_t)t);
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
  throwable_capture((int64_t)(intptr_t)t);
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
  if (k == NULL) return;
  k = jc_class_resolve_active(k);
#ifdef JC_DEBUG
  jc_jvmti_on_class_prepare(k);
#endif
  if (jc_dynamic_is_class(k)) jc_dynamic_before_init(k);
  if (k->init == NULL) return;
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
      jc_cond_wait(&rec->cv, &rec->mu);
      continue;
    }
    rec->state = JC_INIT_RUNNING;
    rec->owner = pthread_self();
    void (*body)(void) = k->init;
    pthread_mutex_unlock(&rec->mu);

    int64_t prev_loader = jc_class_set_active(k);
    jc_frame *f = (jc_frame *)jc_frame_push();
    jc_frame_arm();
    int r = setjmp(f->env);
    if (r == 0) {
      body();
      jc_frame_pop();
      jc_method_leave(prev_loader);
      pthread_mutex_lock(&rec->mu);
      rec->state = JC_INIT_DONE;
      jc_cond_broadcast(&rec->cv);
      pthread_mutex_unlock(&rec->mu);
      return;
    }
    /* jc_throw already removed the frame from the active stack. */
    free(f);
    int64_t exc = jc_take_pending();
    int64_t wrapped = wrap_class_init_error(exc);
    jc_method_leave(prev_loader);
    pthread_mutex_lock(&rec->mu);
    rec->state = JC_INIT_FAILED;
    rec->error = wrapped;
    jc_cond_broadcast(&rec->cv);
    pthread_mutex_unlock(&rec->mu);
    jc_throw(wrapped);
    return;
  }
}

int32_t jc_class_should_initialize(jc_class *k) {
  if (k == NULL || k->init == NULL) return 0;
  jc_init_rec *rec = init_rec_for(k);
  pthread_mutex_lock(&rec->mu);
  int32_t need = rec->state == JC_INIT_UNINITIALIZED;
  pthread_mutex_unlock(&rec->mu);
  return need;
}

void jc_throwable_init(int64_t obj, int64_t msg) {
  if (obj == 0) { jc_throw_null(); return; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = (jc_string *)(intptr_t)msg;
  throwable_capture_ctor(obj);
}

void jc_throwable_init_cause(int64_t obj, int64_t msg, int64_t cause) {
  if (obj == 0) { jc_throw_null(); return; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = (jc_string *)(intptr_t)msg;
  t->cause = (jc_throwable *)(intptr_t)cause;
  throwable_capture_ctor(obj);
}

void jc_throwable_init_cause_only(int64_t obj, int64_t cause) {
  if (obj == 0) { jc_throw_null(); return; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->cause = (jc_throwable *)(intptr_t)cause;
  if (cause != 0) t->message = (jc_string *)(intptr_t)jc_throwable_to_string(cause);
  throwable_capture_ctor(obj);
}

void jc_eie_init_cause(int64_t obj, int64_t cause) {
  if (obj == 0) { jc_throw_null(); return; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = NULL;
  t->cause = (jc_throwable *)(intptr_t)cause;
  throwable_capture_ctor(obj);
}

void jc_undeclared_init_cause(int64_t obj, int64_t cause) {
  if (obj == 0) { jc_throw_null(); return; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  t->message = NULL;
  t->cause = (jc_throwable *)(intptr_t)cause;
  throwable_capture_ctor(obj);
}

void jc_throwable_init_obj(int64_t obj, int64_t detail) {
  if (obj == 0) { jc_throw_null(); return; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  if (detail == 0) {
    t->message = NULL;
  } else {
    jc_object *o = (jc_object *)(intptr_t)detail;
    if (g_string && o->klass == g_string) {
      t->message = (jc_string *)o;
    } else {
      t->message = (jc_string *)(intptr_t)jc_obj_toString(detail);
    }
  }
  throwable_capture_ctor(obj);
}

int64_t jc_throwable_fillInStackTrace(int64_t obj) {
  if (obj == 0) { jc_throw_null(); return 0; }
  throwable_capture(obj);
  return obj;
}

int64_t jc_throwable_fillInStackTraceVirtual(int64_t obj) {
  if (obj == 0) { jc_throw_null(); return 0; }
  jc_class *k = ((jc_object *)(intptr_t)obj)->klass;
  if (k != NULL && k->fill_in_stack_trace != NULL) {
    int64_t (*fn)(int64_t) = (int64_t (*)(int64_t))k->fill_in_stack_trace;
    return fn(obj);
  }
  return jc_throwable_fillInStackTrace(obj);
}

int64_t jc_throwable_getCause(int64_t obj) {
  if (obj == 0) { jc_throw_null(); return 0; }
  return (int64_t)(intptr_t)((jc_throwable *)(intptr_t)obj)->cause;
}

int64_t jc_throwable_initCause(int64_t obj, int64_t cause) {
  if (obj == 0) { jc_throw_null(); return 0; }
  if (cause == obj) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    jc_throwable *iae = (jc_throwable *)jc_alloc(k);
    iae->message = (jc_string *)(intptr_t)jc_string_from_utf8(
        "Self-causation not permitted", 28);
    iae->cause = (jc_throwable *)(intptr_t)obj;
    throwable_capture((int64_t)(intptr_t)iae);
    jc_throw((int64_t)(intptr_t)iae);
    return 0;
  }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  if (t->cause != NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "cause already initialized");
    return 0;
  }
  t->cause = (jc_throwable *)(intptr_t)cause;
  return obj;
}

void jc_throwable_addSuppressed(int64_t obj, int64_t other) {
  if (obj == 0) { jc_throw_null(); return; }
  if (other == 0) {
    jc_throwable *npe = (jc_throwable *)jc_alloc(g_npe);
    npe->message = (jc_string *)(intptr_t)jc_string_from_utf8(
        "Cannot suppress a null exception.", 33);
    throwable_capture((int64_t)(intptr_t)npe);
    jc_throw((int64_t)(intptr_t)npe);
    return;
  }
  if (obj == other) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    jc_throwable *iae = (jc_throwable *)jc_alloc(k);
    iae->message = (jc_string *)(intptr_t)jc_string_from_utf8(
        "Self-suppression not permitted", 30);
    iae->cause = (jc_throwable *)(intptr_t)obj;
    throwable_capture((int64_t)(intptr_t)iae);
    jc_throw((int64_t)(intptr_t)iae);
    return;
  }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  jc_class *k = jc_class_for_name("[Ljava/lang/Throwable;");
  jc_array *old = (jc_array *)(intptr_t)t->suppressed;
  int32_t n = old ? old->length : 0;
  jc_array *na = (jc_array *)jc_newarray(k, n + 1, 8);
  if (n > 0) memcpy(na->data, old->data, (size_t)n * 8);
  *(int64_t *)(na->data + (size_t)n * 8) = other;
  t->suppressed = (int64_t)(intptr_t)na;
}

int64_t jc_throwable_getSuppressed(int64_t obj) {
  if (obj == 0) { jc_throw_null(); return 0; }
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  jc_class *k = jc_class_for_name("[Ljava/lang/Throwable;");
  jc_array *src = (jc_array *)(intptr_t)t->suppressed;
  int32_t n = src ? src->length : 0;
  jc_array *out = (jc_array *)jc_newarray(k, n, 8);
  if (n > 0) memcpy(out->data, src->data, (size_t)n * 8);
  return (int64_t)(intptr_t)out;
}

int64_t jc_throwable_getMessage(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return (int64_t)(intptr_t)((jc_throwable *)(intptr_t)obj)->message;
}

static void print_throwable_at(int64_t obj, const char *indent, const char *prefix, int depth) {
  if (obj == 0 || depth > 16) return;
  jc_throwable *t = (jc_throwable *)(intptr_t)obj;
  fputs(indent, stderr);
  fputs(prefix, stderr);
  print_class_name(stderr, t->klass);
  if (t->message) {
    fputs(": ", stderr);
    print_utf8(stderr, t->message->chars, t->message->length);
  }
  fputc('\n', stderr);
  if (t->stack_trace) {
    if (is_raw_trace(t->stack_trace)) {
      print_raw_trace(t->stack_trace, indent);
    } else {
      jc_array *frames = (jc_array *)(intptr_t)t->stack_trace;
      for (int32_t i = 0; i < frames->length; i++) {
        int64_t e = *(int64_t *)(frames->data + (size_t)i * 8);
        int64_t s = jc_ste_toString(e);
        jc_string *ss = (jc_string *)(intptr_t)s;
        fputs(indent, stderr);
        fputs("\tat ", stderr);
        print_utf8(stderr, ss->chars, ss->length);
        fputc('\n', stderr);
      }
    }
  }
  jc_array *sup = (jc_array *)(intptr_t)t->suppressed;
  if (sup) {
    char childIndent[128];
    size_t n = strlen(indent);
    if (n > sizeof childIndent - 2) n = sizeof childIndent - 2;
    memcpy(childIndent, indent, n);
    childIndent[n] = '\t';
    childIndent[n + 1] = 0;
    for (int32_t i = 0; i < sup->length; i++) {
      int64_t s = *(int64_t *)(sup->data + (size_t)i * 8);
      if (s == 0) continue;
      print_throwable_at(s, childIndent, "Suppressed: ", depth + 1);
    }
  }
  if (t->cause) {
    print_throwable_at((int64_t)(intptr_t)t->cause, indent, "Caused by: ", depth + 1);
  }
}

void jc_print_stack_trace(int64_t obj) {
  if (obj == 0) return;
  print_throwable_at(obj, "", "", 0);
}

/* --------------------------------------------------- W4 collection helpers */

static jc_list *list_of(int64_t li) {
  if (li == 0) jc_throw_null();
  return (jc_list *)(intptr_t)li;
}

static int32_t is_native_map_class(jc_class *k) {
  return class_hierarchy_has(k, "java/util/HashMap") ||
         class_hierarchy_has(k, "java/util/LinkedHashMap") ||
         class_hierarchy_has(k, "java/util/IdentityHashMap") ||
         class_hierarchy_has(k, "java/util/TreeMap") ||
         class_hierarchy_has(k, "java/util/WeakHashMap") ||
         class_hierarchy_has(k, "java/util/EnumMap") ||
         class_hierarchy_has(k, "java/util/Properties") ||
         class_hierarchy_has(k, "java/util/Hashtable") ||
         class_hierarchy_has(k, "java/util/concurrent/ConcurrentHashMap");
}

static jc_map *native_map_of(int64_t mi) {
  if (mi == 0) jc_throw_null();
  jc_class *k = jc_class_of(mi);
  if (k != NULL && !is_native_map_class(k)) {
    jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "not a native map");
  }
  return (jc_map *)(intptr_t)mi;
}

int32_t jc_list_isEmpty(int64_t li) {
  if (is_cow_list_obj(li)) return jc_cow_list_isEmpty(li);
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int32_t r = jc_list_isEmpty(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0) jc_throw_null();
  int32_t r = ((jc_list *)(intptr_t)li)->size == 0;
  if (locked) wrapper_exit(li);
  return r;
}

void jc_list_clear(int64_t li) {
  if (is_cow_list_obj(li)) { jc_cow_list_clear(li); return; }
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    jc_list_clear(target);
    if (locked) wrapper_exit(li);
    return;
  }
  if (li == 0) jc_throw_null();
  ((jc_list *)(intptr_t)li)->size = 0;
  if (locked) wrapper_exit(li);
}

static void list_bounds(jc_list *l, int32_t i) {
  if (i < 0 || i >= l->size) jc_throw_aioobe();
}

int64_t jc_list_set(int64_t li, int32_t i, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_set(li, i, v);
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int64_t r = jc_list_set(target, i, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  if (li == 0) jc_throw_null();
  list_check_null(li, v);
  jc_list *l = list_of(li);
  list_bounds(l, i);
  int64_t old = l->elems[i];
  l->elems[i] = v;
  if (locked) wrapper_exit(li);
  return old;
}

int64_t jc_list_remove_at(int64_t li, int32_t i) {
  if (is_cow_list_obj(li)) return jc_cow_list_remove_at(li, i);
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int64_t r = jc_list_remove_at(target, i);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  list_bounds(l, i);
  int64_t old = l->elems[i];
  if (i + 1 < l->size) memmove(l->elems + i, l->elems + i + 1, sizeof(int64_t) * (size_t)(l->size - i - 1));
  l->size--;
  if (locked) wrapper_exit(li);
  return old;
}

int32_t jc_list_index_of(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_indexOf(li, v);
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int32_t r = jc_list_index_of(target, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  for (int32_t i = 0; i < l->size; i++) {
    if (key_equals(l->elems[i], v)) {
      if (locked) wrapper_exit(li);
      return i;
    }
  }
  if (locked) wrapper_exit(li);
  return -1;
}

int32_t jc_list_last_index_of(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_lastIndexOf(li, v);
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int32_t r = jc_list_last_index_of(target, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  for (int32_t i = l->size - 1; i >= 0; i--) {
    if (key_equals(l->elems[i], v)) {
      if (locked) wrapper_exit(li);
      return i;
    }
  }
  if (locked) wrapper_exit(li);
  return -1;
}

int32_t jc_list_contains(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_contains(li, v);
  return jc_list_index_of(li, v) >= 0;
}

int32_t jc_list_remove_obj(int64_t li, int64_t v) {
  if (is_cow_list_obj(li)) return jc_cow_list_remove_obj(li, v);
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int32_t r = jc_list_remove_obj(target, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int32_t i = -1;
  for (int32_t j = 0; j < l->size; j++) {
    if (key_equals(l->elems[j], v)) { i = j; break; }
  }
  if (i < 0) {
    if (locked) wrapper_exit(li);
    return 0;
  }
  jc_list_remove_at(li, i);
  if (locked) wrapper_exit(li);
  return 1;
}

int32_t jc_list_remove_last_obj(int64_t li, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int32_t r = jc_list_remove_last_obj(target, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int32_t idx = -1;
  for (int32_t i = l->size - 1; i >= 0; i--) {
    if (key_equals(l->elems[i], v)) { idx = i; break; }
  }
  if (idx < 0) {
    if (locked) wrapper_exit(li);
    return 0;
  }
  if (idx + 1 < l->size) memmove(l->elems + idx, l->elems + idx + 1, sizeof(int64_t) * (size_t)(l->size - idx - 1));
  l->size--;
  if (locked) wrapper_exit(li);
  return 1;
}

int32_t jc_list_addAll_at(int64_t li, int32_t idx, int64_t other) {
  if (li == 0 || other == 0) jc_throw_null();
  if (is_cow_list_obj(li)) {
    jc_list *src0 = (jc_list *)(intptr_t)coll_to_list(other);
    for (int32_t k = 0; k < src0->size; k++) jc_cow_list_add_at(li, idx + k, src0->elems[k]);
    return src0->size > 0;
  }
  jc_list *dst = (jc_list *)(intptr_t)li;
  int64_t srcObj = coll_to_list(other);
  jc_list *src = (jc_list *)(intptr_t)srcObj;
  if (idx < 0 || idx > dst->size) jc_throw_index(idx, dst->size);
  if (src->size <= 0) return 0;
  int32_t n = src->size;
  int64_t *tmp = NULL;
  if (dst == src) {
    tmp = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
    memcpy(tmp, src->elems, sizeof(int64_t) * (size_t)n);
  }
  list_grow(dst, n);
  if (idx < dst->size) memmove(dst->elems + idx + n, dst->elems + idx, sizeof(int64_t) * (size_t)(dst->size - idx));
  memcpy(dst->elems + idx, tmp ? tmp : src->elems, sizeof(int64_t) * (size_t)n);
  dst->size += n;
  return 1;
}

void jc_list_add_at(int64_t li, int32_t i, int64_t v) {
  if (is_cow_list_obj(li)) { jc_cow_list_add_at(li, i, v); return; }
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    jc_list_add_at(target, i, v);
    if (locked) wrapper_exit(li);
    return;
  }
  if (li == 0) jc_throw_null();
  list_check_null(li, v);
  jc_list *l = list_of(li);
  if (i < 0 || i > l->size) jc_throw_aioobe();
  list_grow(l, 1);
  if (i < l->size) memmove(l->elems + i + 1, l->elems + i, sizeof(int64_t) * (size_t)(l->size - i));
  l->elems[i] = v;
  l->size++;
  if (locked) wrapper_exit(li);
}

int64_t jc_list_to_string(int64_t li) {
  if (is_cow_list_obj(li)) return jc_cow_list_to_string(li);
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_to_string(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < l->size; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, l->elems[i]);
  }
  jc_sb_append_char(sb, ']');
  int64_t r = jc_sb_to_string(sb);
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_map_get_or(int64_t mi, int64_t k, int64_t def) {
  if (is_skipmap_obj(mi)) return jc_skipmap_get_or(mi, k, def);
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int64_t r = jc_map_get_or(target, k, def);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (is_tree_map(mi)) {
    int64_t r = jc_tree_get_or(mi, k, def);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if ((m->flags & JC_MAP_ENUM_ORDER) && (k == 0 || !enum_key_matches(m, k))) {
    if (locked) wrapper_exit(mi);
    return def;
  }
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int32_t i = map_find(m, k);
  int64_t r = i >= 0 ? m->vals[i] : def;
  if (i >= 0) map_touch(m, i);
  if (locked) wrapper_exit(mi);
  return r;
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
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_putIfAbsent(target, k, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (jc_map_contains(mi, k)) {
    int64_t r = jc_map_get(mi, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  int64_t r = jc_map_put(mi, k, v);
  if (locked) wrapper_exit(mi);
  return r;
}

int64_t jc_map_computeIfAbsent(int64_t mi, int64_t k, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_computeIfAbsent(mi, k, fn);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_computeIfAbsent(target, k, fn);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (jc_map_contains(mi, k)) {
    int64_t r = jc_map_get(mi, k);
    if (locked) wrapper_exit(mi);
    return r;
  }
  int64_t v = map_call_fn1(fn, k);
  if (v != 0) jc_map_put(mi, k, v);
  if (locked) wrapper_exit(mi);
  return v;
}

int64_t jc_map_computeIfPresent(int64_t mi, int64_t k, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_computeIfPresent(mi, k, fn);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_computeIfPresent(target, k, fn);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (!jc_map_contains(mi, k)) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  int64_t old = jc_map_get(mi, k);
  int64_t v = map_call_bifn(fn, k, old);
  if (v == 0) jc_map_remove(mi, k);
  else jc_map_put(mi, k, v);
  if (locked) wrapper_exit(mi);
  return v;
}

int64_t jc_map_compute(int64_t mi, int64_t k, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_compute(mi, k, fn);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_compute(target, k, fn);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  int64_t old = jc_map_contains(mi, k) ? jc_map_get(mi, k) : 0;
  int64_t v = map_call_bifn(fn, k, old);
  if (v == 0) jc_map_remove(mi, k);
  else jc_map_put(mi, k, v);
  if (locked) wrapper_exit(mi);
  return v;
}

int64_t jc_map_merge(int64_t mi, int64_t k, int64_t v, int64_t fn) {
  if (is_skipmap_obj(mi)) return jc_skipmap_merge(mi, k, v, fn);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_merge(target, k, v, fn);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (!jc_map_contains(mi, k)) {
    if (v != 0) jc_map_put(mi, k, v);
    if (locked) wrapper_exit(mi);
    return v;
  }
  int64_t old = jc_map_get(mi, k);
  int64_t nv = map_call_bifn(fn, old, v);
  if (nv == 0) jc_map_remove(mi, k);
  else jc_map_put(mi, k, nv);
  if (locked) wrapper_exit(mi);
  return nv;
}

int64_t jc_map_replace(int64_t mi, int64_t k, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_replace(mi, k, v);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_replace(target, k, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (!jc_map_contains(mi, k)) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  int64_t old = jc_map_get(mi, k);
  jc_map_put(mi, k, v);
  if (locked) wrapper_exit(mi);
  return old;
}

int32_t jc_map_replace_kvv(int64_t mi, int64_t k, int64_t expect, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_replace_kvv(mi, k, expect, v);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int32_t r = jc_map_replace_kvv(target, k, expect, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (!jc_map_contains(mi, k)) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  int64_t old = jc_map_get(mi, k);
  if (!key_equals(old, expect)) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  jc_map_put(mi, k, v);
  if (locked) wrapper_exit(mi);
  return 1;
}

void jc_map_forEach(int64_t mi, int64_t fn) {
  if (is_skipmap_obj(mi)) { jc_skipmap_forEach(mi, fn); return; }
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    jc_map_forEach(target, fn);
    if (locked) wrapper_exit(mi);
    return;
  }
  if (mi == 0) jc_throw_null();
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  for (int32_t i = 0; i < m->size; i++) map_call_biconsumer(fn, m->keys[i], m->vals[i]);
  if (locked) wrapper_exit(mi);
}

void jc_map_replaceAll(int64_t mi, int64_t fn) {
  if (is_skipmap_obj(mi)) { jc_skipmap_replaceAll(mi, fn); return; }
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    jc_map_replaceAll(target, fn);
    if (locked) wrapper_exit(mi);
    return;
  }
  if (mi == 0) jc_throw_null();
  if (is_tree_map(mi)) {
    jc_map *m = (jc_map *)(intptr_t)mi;
    int32_t n = m->size;
    for (int32_t i = 0; i < n; i++) {
      int64_t k = m->keys[i];
      int64_t old = m->vals[i];
      int64_t nv = map_call_bifn(fn, k, old);
      jc_map_put(mi, k, nv);
    }
    if (locked) wrapper_exit(mi);
    return;
  }
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  for (int32_t i = 0; i < m->size; i++) {
    m->vals[i] = map_call_bifn(fn, m->keys[i], m->vals[i]);
  }
  if (locked) wrapper_exit(mi);
}

int64_t jc_map_search_threshold(int64_t mi, int64_t threshold, int64_t fn) {
  (void)threshold;
  return jc_map_search(mi, fn);
}

int64_t jc_map_search(int64_t mi, int64_t fn) {
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int64_t r = jc_map_search(target, fn);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  jc_map *m = (jc_map *)(intptr_t)mi;
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  for (int32_t i = 0; i < m->size; i++) {
    int64_t r = map_call_bifn(fn, m->keys[i], m->vals[i]);
    if (r != 0) {
      if (locked) wrapper_exit(mi);
      return r;
    }
  }
  if (locked) wrapper_exit(mi);
  return 0;
}

int32_t jc_map_contains_value(int64_t mi, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_contains_value(mi, v);
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int32_t r = jc_map_contains_value(target, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = native_map_of(mi);
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  for (int32_t i = 0; i < m->size; i++) {
    if (key_equals(m->vals[i], v)) {
      if (locked) wrapper_exit(mi);
      return 1;
    }
  }
  if (locked) wrapper_exit(mi);
  return 0;
}

int64_t jc_map_put_all(int64_t mi, int64_t other) {
  if (is_skipmap_obj(mi)) { jc_skipmap_putAll(mi, other); return 0; }
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int64_t r = jc_map_put_all(target, other);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0 || other == 0) jc_throw_null();
  int64_t keys = jc_map_keySet(other);
  int64_t it = jc_set_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(other, k);
    jc_map_put(mi, k, v);
  }
  if (locked) wrapper_exit(mi);
  return 0;
}

int32_t jc_map_remove_kv(int64_t mi, int64_t k, int64_t v) {
  if (is_skipmap_obj(mi)) return jc_skipmap_remove_kv(mi, k, v);
  int64_t target; int32_t locked = wrapper_enter(mi, 1, &target);
  if (target != mi) {
    int32_t r = jc_map_remove_kv(target, k, v);
    if (locked) wrapper_exit(mi);
    return r;
  }
  if (mi == 0) jc_throw_null();
  if (!jc_map_contains(mi, k)) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  int64_t old = jc_map_get(mi, k);
  if (!key_equals(old, v)) {
    if (locked) wrapper_exit(mi);
    return 0;
  }
  jc_map_remove(mi, k);
  if (locked) wrapper_exit(mi);
  return 1;
}

int64_t jc_map_values(int64_t mi) {
  if (is_skipmap_obj(mi)) return jc_skipmap_values(mi);
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int64_t inner = jc_map_values(target);
    if (locked) wrapper_exit(mi);
    int32_t wk = wrapper_kind(mi);
    if (wk == JC_WRAP_UNMOD_MAP) return wrapper_new("java/util/Collections$UnmodifiableCollection", inner);
    return wrapper_new_mutex("java/util/Collections$SynchronizedCollection", inner, wrapper_mutex(mi));
  }
  if (mi == 0) jc_throw_null();
  jc_map *m = native_map_of(mi);
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  for (int32_t i = 0; i < m->size; i++) jc_list_add((int64_t)(intptr_t)o, m->vals[i]);
  int64_t r = (int64_t)(intptr_t)o;
  if (locked) wrapper_exit(mi);
  return r;
}

int64_t jc_map_to_string(int64_t mi) {
  if (is_skipmap_obj(mi)) return jc_skipmap_to_string(mi);
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int64_t r = jc_map_to_string(target);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_map *m = native_map_of(mi);
  if (m->flags & JC_MAP_WEAK) map_weak_purge(m);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < m->size; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, m->keys[i]);
    jc_sb_append_char(sb, '=');
    jc_sb_append_obj(sb, m->vals[i]);
  }
  jc_sb_append_char(sb, '}');
  int64_t r = jc_sb_to_string(sb);
  if (locked) wrapper_exit(mi);
  return r;
}

int32_t jc_map_isEmpty(int64_t mi) {
  if (is_skipmap_obj(mi)) return jc_skipmap_isEmpty(mi);
  return jc_map_size(mi) == 0;
}

int32_t jc_set_isEmpty(int64_t s) { return jc_set_size(s) == 0; }

int64_t jc_set_to_string(int64_t s) {
  int64_t target; int32_t locked = wrapper_enter(s, 0, &target);
  if (target != s) {
    int64_t r = jc_set_to_string(target);
    if (locked) wrapper_exit(s);
    return r;
  }
  if (s == 0) jc_throw_null();
  if (is_cow_set_obj(s)) return jc_cow_set_to_string(s);
  if (is_skipset_obj(s)) return jc_skipset_to_string(s);
  if (is_treeset_obj(s)) return jc_treeset_to_string(s);
  jc_class *sk = jc_class_of(s);
  if (sk != NULL && strcmp(sk->name, "java/util/TreeSet") == 0 && wrapper_kind(s) == 0) {
    return jc_treeset_to_string(s);
  }
  jc_iter *set = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (set == NULL) return jc_string_from_utf8("[]", 2);
  int32_t n = jc_map_size(set->owner);
  jc_map *m = (jc_map *)(intptr_t)set->owner;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < n; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    if (set->kind == 2) jc_sb_append_obj(sb, make_entry_guard(set->owner, i, set->guard));
    else jc_sb_append_obj(sb, m->keys[i]);
  }
  jc_sb_append_char(sb, ']');
  int64_t r = jc_sb_to_string(sb);
  if (locked) wrapper_exit(s);
  return r;
}

int64_t jc_map_clone(int64_t mi) {
  if (mi == 0) jc_throw_null();
  int64_t target; int32_t locked = wrapper_enter(mi, 0, &target);
  if (target != mi) {
    int64_t r = jc_map_clone(target);
    if (locked) wrapper_exit(mi);
    return r;
  }
  jc_class *k = jc_class_of(mi);
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_map *m = (jc_map *)(intptr_t)mi;
  int32_t flags = m->flags;
  jc_map_init_copy((int64_t)(intptr_t)o, mi, flags);
  if ((flags & JC_MAP_ENUM_ORDER) != 0) ((jc_map *)(intptr_t)o)->aux = m->aux;
  if (locked) wrapper_exit(mi);
  return (int64_t)(intptr_t)o;
}

int32_t jc_map_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (jc_map_size(a) != jc_map_size(b)) return 0;
  int64_t keys = jc_map_keySet(a);
  int64_t it = jc_set_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    if (!jc_map_contains(b, k)) return 0;
    if (!key_equals(jc_map_get(a, k), jc_map_get(b, k))) return 0;
  }
  return 1;
}

int32_t jc_map_hashCode(int64_t mi) {
  if (mi == 0) return 0;
  int64_t keys = jc_map_keySet(mi);
  int64_t it = jc_set_iterator(keys);
  int32_t h = 0;
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(mi, k);
    int32_t kh = (int32_t)map_hash(k);
    int32_t vh = (int32_t)map_hash(v);
    h += kh ^ vh;
  }
  return h;
}

int32_t jc_list_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *listIface = jc_class_for_name("java/util/List");
  if (listIface != NULL && !jc_instanceof(b, listIface)) return 0;
  int32_t n = jc_list_size(a);
  if (n != jc_list_size(b)) return 0;
  for (int32_t i = 0; i < n; i++) {
    if (!key_equals(jc_list_get(a, i), jc_list_get(b, i))) return 0;
  }
  return 1;
}

int32_t jc_list_hashCode(int64_t a) {
  if (a == 0) return 0;
  int32_t n = jc_list_size(a);
  int32_t h = 1;
  for (int32_t i = 0; i < n; i++) {
    int64_t v = jc_list_get(a, i);
    h = 31 * h + (int32_t)map_hash(v);
  }
  return h;
}

int32_t jc_set_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *setIface = jc_class_for_name("java/util/Set");
  if (setIface != NULL && !jc_instanceof(b, setIface)) return 0;
  if (jc_coll_size(a) != jc_coll_size(b)) return 0;
  int64_t it = jc_coll_iterator(a);
  while (jc_iter_hasNext(it)) {
    if (!jc_coll_contains(b, jc_iter_next(it))) return 0;
  }
  return 1;
}

int32_t jc_set_hashCode(int64_t a) {
  if (a == 0) return 0;
  int32_t h = 0;
  int64_t it = jc_coll_iterator(a);
  while (jc_iter_hasNext(it)) h += (int32_t)map_hash(jc_iter_next(it));
  return h;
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
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    list_sort_with(target, natural, cmp);
    if (locked) wrapper_exit(li);
    return;
  }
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
  if (locked) wrapper_exit(li);
}

void jc_collections_sort(int64_t list) { list_sort_with(list, 1, 0); }
void jc_collections_sort_cmp(int64_t list, int64_t cmp) { list_sort_with(list, 0, cmp); }

void jc_collections_reverse(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    jc_collections_reverse(target);
    if (locked) wrapper_exit(li);
    return;
  }
  jc_list *l = list_of(li);
  for (int32_t i = 0, j = l->size - 1; i < j; i++, j--) {
    int64_t t = l->elems[i];
    l->elems[i] = l->elems[j];
    l->elems[j] = t;
  }
  if (locked) wrapper_exit(li);
}

void jc_collections_swap(int64_t li, int32_t i, int32_t j) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    jc_collections_swap(target, i, j);
    if (locked) wrapper_exit(li);
    return;
  }
  jc_list *l = list_of(li);
  list_bounds(l, i);
  list_bounds(l, j);
  int64_t t = l->elems[i];
  l->elems[i] = l->elems[j];
  l->elems[j] = t;
  if (locked) wrapper_exit(li);
}

int32_t jc_collections_frequency(int64_t li, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int32_t r = jc_collections_frequency(target, v);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int32_t n = 0;
  for (int32_t i = 0; i < l->size; i++) {
    if (key_equals(l->elems[i], v)) n++;
  }
  if (locked) wrapper_exit(li);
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
  return jc_collections_unmodifiable_list(l);
}

int64_t jc_collections_empty_map(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_collections_empty_set(void) {
  return jc_map_keySet(jc_collections_empty_map());
}


int64_t jc_collections_unmodifiable_list(int64_t l) {
  return wrapper_new("java/util/Collections$UnmodifiableList", l);
}
int64_t jc_collections_unmodifiable_map(int64_t m) {
  return wrapper_new("java/util/Collections$UnmodifiableMap", m);
}
int64_t jc_collections_unmodifiable_set(int64_t s) {
  return wrapper_new("java/util/Collections$UnmodifiableSet", s);
}
int64_t jc_collections_unmodifiable_collection(int64_t c, int32_t kind) {
  (void)kind;
  return wrapper_new("java/util/Collections$UnmodifiableCollection", c);
}
int64_t jc_collections_synchronized_list(int64_t l) {
  return wrapper_new("java/util/Collections$SynchronizedList", l);
}
int64_t jc_collections_synchronized_map(int64_t m) {
  return wrapper_new("java/util/Collections$SynchronizedMap", m);
}
int64_t jc_collections_synchronized_set(int64_t s) {
  return wrapper_new("java/util/Collections$SynchronizedSet", s);
}
int64_t jc_collections_synchronized_collection(int64_t c, int32_t kind) {
  (void)kind;
  return wrapper_new("java/util/Collections$SynchronizedCollection", c);
}
int64_t jc_collections_unmodifiable_sorted_set(int64_t s) {
  return wrapper_new("java/util/Collections$UnmodifiableSortedSet", s);
}
int64_t jc_collections_unmodifiable_navigable_set(int64_t s) {
  return wrapper_new("java/util/Collections$UnmodifiableNavigableSet", s);
}
int64_t jc_collections_unmodifiable_sorted_map(int64_t m) {
  return wrapper_new("java/util/Collections$UnmodifiableSortedMap", m);
}
int64_t jc_collections_unmodifiable_navigable_map(int64_t m) {
  return wrapper_new("java/util/Collections$UnmodifiableNavigableMap", m);
}
int64_t jc_collections_synchronized_sorted_set(int64_t s) {
  return wrapper_new("java/util/Collections$SynchronizedSortedSet", s);
}
int64_t jc_collections_synchronized_navigable_set(int64_t s) {
  return wrapper_new("java/util/Collections$SynchronizedNavigableSet", s);
}
int64_t jc_collections_synchronized_sorted_map(int64_t m) {
  return wrapper_new("java/util/Collections$SynchronizedSortedMap", m);
}
int64_t jc_collections_synchronized_navigable_map(int64_t m) {
  return wrapper_new("java/util/Collections$SynchronizedNavigableMap", m);
}

/* ------------------------- Java 9+ immutable collection factories */

static int64_t immutable_new_list(void) {
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static int64_t immutable_new_set(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashSet"));
  jc_hashset_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static int64_t immutable_new_map(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static void immutable_require_nonnull(int64_t v) {
  if (v == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "null element");
}

static int64_t immutable_list_from_values(const int64_t *vals, int32_t n) {
  int64_t l = immutable_new_list();
  for (int32_t i = 0; i < n; i++) {
    immutable_require_nonnull(vals[i]);
    jc_list_add(l, vals[i]);
  }
  return jc_collections_unmodifiable_list(l);
}

static int64_t immutable_set_from_values(const int64_t *vals, int32_t n, int32_t reject_dup) {
  int64_t s = immutable_new_set();
  for (int32_t i = 0; i < n; i++) {
    immutable_require_nonnull(vals[i]);
    if (reject_dup && jc_set_contains(s, vals[i])) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "duplicate element");
    }
    jc_set_add(s, vals[i]);
  }
  return jc_collections_unmodifiable_set(s);
}

static int64_t immutable_map_from_pairs(const int64_t *pairs, int32_t npairs, int32_t reject_dup) {
  int64_t m = immutable_new_map();
  for (int32_t i = 0; i < npairs; i++) {
    int64_t k = pairs[i * 2], v = pairs[i * 2 + 1];
    immutable_require_nonnull(k);
    immutable_require_nonnull(v);
    if (reject_dup && jc_map_contains(m, k)) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "duplicate key");
    }
    jc_map_put(m, k, v);
  }
  return jc_collections_unmodifiable_map(m);
}

int64_t jc_list_of(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4,
                   int64_t a5, int64_t a6, int64_t a7, int64_t a8, int64_t a9, int32_t n) {
  int64_t vals[10] = {a0, a1, a2, a3, a4, a5, a6, a7, a8, a9};
  if (n < 0) n = 0;
  if (n > 10) n = 10;
  return immutable_list_from_values(vals, n);
}

int64_t jc_list_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *elems = (int64_t *)a->data;
  return immutable_list_from_values(elems, a->length);
}

int64_t jc_list_copy_of(int64_t coll) {
  if (coll == 0) jc_throw_null();
  jc_list *src = (jc_list *)(intptr_t)coll_to_list(coll);
  return immutable_list_from_values(src->elems, src->size);
}

int64_t jc_set_of(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4,
                  int64_t a5, int64_t a6, int64_t a7, int64_t a8, int64_t a9, int32_t n) {
  int64_t vals[10] = {a0, a1, a2, a3, a4, a5, a6, a7, a8, a9};
  if (n < 0) n = 0;
  if (n > 10) n = 10;
  return immutable_set_from_values(vals, n, 1);
}

int64_t jc_set_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *elems = (int64_t *)a->data;
  return immutable_set_from_values(elems, a->length, 1);
}

int64_t jc_set_copy_of(int64_t coll) {
  if (coll == 0) jc_throw_null();
  jc_list *src = (jc_list *)(intptr_t)coll_to_list(coll);
  return immutable_set_from_values(src->elems, src->size, 0);
}

int64_t jc_map_of(int64_t k0, int64_t v0, int64_t k1, int64_t v1, int64_t k2, int64_t v2,
                  int64_t k3, int64_t v3, int64_t k4, int64_t v4, int64_t k5, int64_t v5,
                  int64_t k6, int64_t v6, int64_t k7, int64_t v7, int64_t k8, int64_t v8,
                  int64_t k9, int64_t v9, int32_t npairs) {
  int64_t pairs[20] = {k0, v0, k1, v1, k2, v2, k3, v3, k4, v4,
                       k5, v5, k6, v6, k7, v7, k8, v8, k9, v9};
  if (npairs < 0) npairs = 0;
  if (npairs > 10) npairs = 10;
  return immutable_map_from_pairs(pairs, npairs, 1);
}

int64_t jc_map_of_entries(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *elems = (int64_t *)a->data;
  int64_t m = immutable_new_map();
  for (int32_t i = 0; i < a->length; i++) {
    if (elems[i] == 0) jc_throw_null();
    JcEntry *e = entry_of(elems[i]);
    immutable_require_nonnull(e->key);
    immutable_require_nonnull(e->value);
    if (jc_map_contains(m, e->key)) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "duplicate key");
    }
    jc_map_put(m, e->key, e->value);
  }
  return jc_collections_unmodifiable_map(m);
}

int64_t jc_map_entry_fixed(int64_t k, int64_t v) {
  immutable_require_nonnull(k);
  immutable_require_nonnull(v);
  return jc_map_entry_new(-1, k, v);
}

int64_t jc_map_copy_of(int64_t src) {
  if (src == 0) jc_throw_null();
  int64_t keys = jc_map_keySet(src);
  int64_t it = jc_set_iterator(keys);
  int64_t m = immutable_new_map();
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(src, k);
    immutable_require_nonnull(k);
    immutable_require_nonnull(v);
    jc_map_put(m, k, v);
  }
  return jc_collections_unmodifiable_map(m);
}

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
  if (consumer == 0) jc_throw_null();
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

int32_t jc_string_contains(int64_t s, int64_t sub) {
  if (sub == 0) jc_throw_null();
  jc_class *k = jc_class_of(sub);
  if (k == NULL || strcmp(k->name, "java/lang/String") != 0) sub = jc_obj_toString(sub);
  return jc_str_indexOf_str(s, sub, 0) >= 0;
}

int32_t jc_string_lastIndexOf_char(int64_t s, int32_t ch) {
  return jc_str_lastIndexOf_char_from(s, ch, 0x7fffffff);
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
    char msg[64];
    snprintf(msg, sizeof msg, "count is negative: %d", n);
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
  }
  if (str->length > 0 && (int64_t)str->length * (int64_t)n > 2147483639LL) {
    jc_throw_class(g_oom != NULL ? g_oom : jc_class_for_name("java/lang/OutOfMemoryError"),
                   "Required length exceeds implementation limit");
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
  int32_t desc; /* 1 when this view iterates in descending order */
  int32_t _pad;
  int64_t root;      /* backing root object, 0 for a root map */
  int64_t view_next; /* root: head of view list; view: next sibling */
  int64_t from;      /* lower bound in root order */
  int64_t to;        /* upper bound in root order */
  int32_t flags;     /* TREE_HAS_FROM/FROM_INC/HAS_TO/TO_INC */
  int32_t _pad2;
} jc_treemap;

#define TREE_HAS_FROM 1
#define TREE_FROM_INC 2
#define TREE_HAS_TO 4
#define TREE_TO_INC 8

int64_t jc_tree_put(int64_t o, int64_t k, int64_t v);

static int32_t is_tree_map(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/TreeMap") == 0;
}

static jc_treemap *tree_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_treemap *)(intptr_t)o;
}

static jc_treemap *tree_root(jc_treemap *t) {
  while (t->root != 0) t = (jc_treemap *)(intptr_t)t->root;
  return t;
}

/* tree_compare orders keys using the backing comparator in ascending root order. */
static int32_t tree_compare(jc_treemap *t, int64_t a, int64_t b) {
  jc_treemap *r = tree_root(t);
  if (r->cmp == 0) {
    if (a == 0 || b == 0) jc_throw_null();
    return natural_compare(a, b);
  }
  jc_class *iface = jc_class_for_name("java/util/Comparator");
  void *fn = jc_itab_lookup(jc_class_of(r->cmp), iface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(r->cmp, a, b);
}

static void tree_reset(jc_treemap *t, int64_t cmp) {
  t->size = 0;
  t->cap = 0;
  t->keys = NULL;
  t->vals = NULL;
  t->cmp = cmp;
  t->desc = 0;
  t->_pad = 0;
  t->root = 0;
  t->view_next = 0;
  t->from = 0;
  t->to = 0;
  t->flags = 0;
  t->_pad2 = 0;
}

void jc_tree_init(int64_t o) { tree_reset(tree_of(o), 0); }

void jc_tree_init_cmp(int64_t o, int64_t cmp) {
  if (cmp == 0) jc_throw_null();
  tree_reset(tree_of(o), cmp);
}

static void tree_copy_entries(jc_treemap *t, int64_t src) {
  int64_t keys = jc_map_keySet(src);
  int64_t it = jc_set_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(src, k);
    jc_tree_put((int64_t)(intptr_t)t, k, v);
  }
}

void jc_tree_init_map(int64_t o, int64_t m) {
  if (o == 0 || m == 0) jc_throw_null();
  jc_treemap *t = tree_of(o);
  tree_reset(t, 0);
  tree_copy_entries(t, m);
}

void jc_tree_init_sorted(int64_t o, int64_t m) {
  if (o == 0 || m == 0) jc_throw_null();
  int64_t cmp = jc_tree_comparator(m);
  jc_treemap *t = tree_of(o);
  tree_reset(t, cmp);
  tree_copy_entries(t, m);
}

int64_t jc_tree_comparator(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_tree_comparator(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (o == 0) jc_throw_null();
  jc_treemap *t = tree_of(o);
  int64_t r = t->cmp;
  if (t->desc) r = r == 0 ? jc_comparator_reverse() : jc_comparator_reversed_cmp(r);
  if (locked) wrapper_exit(o);
  return r;
}

static int32_t tree_key_in_range(jc_treemap *v, int64_t k) {
  if (v->root == 0) return 1;
  if (v->flags & TREE_HAS_FROM) {
    int32_t c = tree_compare(v, k, v->from);
    if (c < 0 || (c == 0 && !(v->flags & TREE_FROM_INC))) return 0;
  }
  if (v->flags & TREE_HAS_TO) {
    int32_t c = tree_compare(v, k, v->to);
    if (c > 0 || (c == 0 && !(v->flags & TREE_TO_INC))) return 0;
  }
  return 1;
}

static void tree_refresh_view(jc_treemap *v) {
  jc_treemap *r = tree_root(v);
  int32_t count = 0;
  for (int32_t i = 0; i < r->size; i++) {
    if (tree_key_in_range(v, r->keys[i])) count++;
  }
  if (count == 0) {
    v->size = 0;
    v->cap = 0;
    v->keys = NULL;
    v->vals = NULL;
    return;
  }
  int64_t *keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)count);
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)count);
  int32_t at = 0;
  if (!v->desc) {
    for (int32_t i = 0; i < r->size && at < count; i++) {
      if (!tree_key_in_range(v, r->keys[i])) continue;
      keys[at] = r->keys[i];
      vals[at] = r->vals[i];
      at++;
    }
  } else {
    for (int32_t i = r->size; i-- > 0 && at < count;) {
      if (!tree_key_in_range(v, r->keys[i])) continue;
      keys[at] = r->keys[i];
      vals[at] = r->vals[i];
      at++;
    }
  }
  v->size = count;
  v->cap = count;
  v->keys = keys;
  v->vals = vals;
}

static void tree_refresh_all_views(jc_treemap *r) {
  for (int64_t node = r->view_next; node != 0;) {
    jc_treemap *v = (jc_treemap *)(intptr_t)node;
    int64_t next = v->view_next;
    tree_refresh_view(v);
    node = next;
  }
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
  if (t->cmp == 0 && k == 0) jc_throw_null();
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

static int64_t tree_wrap_like(int64_t orig, int64_t inner) {
  int32_t wk = wrapper_kind(orig);
  if (wk == JC_WRAP_NONE) return inner;
  return wrapper_new_like(orig, inner);
}

static int64_t tree_put_raw(jc_treemap *t, int64_t k, int64_t v) {
  if (t->size == 0) tree_compare(t, k, k);
  int32_t at = tree_search(t, k);
  if (at >= 0) {
    int64_t old = t->vals[at];
    t->vals[at] = v;
    tree_refresh_all_views(t);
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
  tree_refresh_all_views(t);
  return 0;
}

int64_t jc_tree_put(int64_t o, int64_t k, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int64_t r = jc_tree_put(target, k, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  if (t->root != 0) {
    if (!tree_key_in_range(t, k)) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "key out of range");
    }
    int64_t r = tree_put_raw(tree_root(t), k, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t r = tree_put_raw(t, k, v);
  if (locked) wrapper_exit(o);
  return r;
}

static int32_t tree_bound_allowed(jc_treemap *parent, int64_t key, int32_t inclusive) {
  if (parent->root == 0) return 1;
  if (parent->flags & TREE_HAS_FROM) {
    int32_t c = tree_compare(parent, key, parent->from);
    if (c < 0) return 0;
    if (c == 0 && inclusive && !(parent->flags & TREE_FROM_INC)) return 0;
  }
  if (parent->flags & TREE_HAS_TO) {
    int32_t c = tree_compare(parent, key, parent->to);
    if (c > 0) return 0;
    if (c == 0 && inclusive && !(parent->flags & TREE_TO_INC)) return 0;
  }
  return 1;
}

static int64_t tree_make_view(jc_treemap *parent, int32_t desc, int32_t reqFlags,
                              int64_t reqFrom, int64_t reqTo) {
  jc_treemap *root = tree_root(parent);
  int64_t from = 0, to = 0;
  int32_t flags = 0;
  if (parent->root != 0) {
    flags = parent->flags;
    from = parent->from;
    to = parent->to;
  }
  if (reqFlags & TREE_HAS_FROM) {
    int32_t inc = (reqFlags & TREE_FROM_INC) != 0;
    if (flags & TREE_HAS_FROM) {
      int32_t c = tree_compare(parent, reqFrom, from);
      if (c > 0) {
        from = reqFrom;
        flags = (flags & ~TREE_FROM_INC) | (inc ? TREE_FROM_INC : 0);
      } else if (c == 0) {
        int32_t both = ((flags & TREE_FROM_INC) != 0) && inc;
        flags = (flags & ~TREE_FROM_INC) | (both ? TREE_FROM_INC : 0);
      }
    } else {
      flags |= TREE_HAS_FROM;
      from = reqFrom;
      if (inc) flags |= TREE_FROM_INC;
      else flags &= ~TREE_FROM_INC;
    }
  }
  if (reqFlags & TREE_HAS_TO) {
    int32_t inc = (reqFlags & TREE_TO_INC) != 0;
    if (flags & TREE_HAS_TO) {
      int32_t c = tree_compare(parent, reqTo, to);
      if (c < 0) {
        to = reqTo;
        flags = (flags & ~TREE_TO_INC) | (inc ? TREE_TO_INC : 0);
      } else if (c == 0) {
        int32_t both = ((flags & TREE_TO_INC) != 0) && inc;
        flags = (flags & ~TREE_TO_INC) | (both ? TREE_TO_INC : 0);
      }
    } else {
      flags |= TREE_HAS_TO;
      to = reqTo;
      if (inc) flags |= TREE_TO_INC;
      else flags &= ~TREE_TO_INC;
    }
  }
  jc_object *obj = (jc_object *)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_treemap *v = (jc_treemap *)(intptr_t)obj;
  v->size = 0;
  v->cap = 0;
  v->keys = NULL;
  v->vals = NULL;
  v->cmp = root->cmp;
  v->desc = desc;
  v->_pad = 0;
  v->root = (int64_t)(intptr_t)root;
  v->view_next = root->view_next;
  v->from = from;
  v->to = to;
  v->flags = flags;
  v->_pad2 = 0;
  root->view_next = (int64_t)(intptr_t)obj;
  tree_refresh_view(v);
  return (int64_t)(intptr_t)obj;
}

int64_t jc_tree_sub_map(int64_t o, int64_t from, int32_t fromInc, int64_t to, int32_t toInc) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t inner = tree_wrap_like(o, jc_tree_sub_map(target, from, fromInc, to, toInc));
    if (locked) wrapper_exit(o);
    return inner;
  }
  if (o == 0) jc_throw_null();
  jc_treemap *p = tree_of(o);
  if (!tree_bound_allowed(p, from, fromInc)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "fromKey out of range");
  }
  if (!tree_bound_allowed(p, to, toInc)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "toKey out of range");
  }
  int32_t c = tree_compare(p, from, to);
  if ((!p->desc && c > 0) || (p->desc && c < 0)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "fromKey > toKey");
  }
  int32_t flags;
  int64_t lo, hi;
  if (!p->desc) {
    flags = TREE_HAS_FROM | TREE_HAS_TO | (fromInc ? TREE_FROM_INC : 0) | (toInc ? TREE_TO_INC : 0);
    lo = from;
    hi = to;
  } else {
    flags = TREE_HAS_FROM | TREE_HAS_TO | (toInc ? TREE_FROM_INC : 0) | (fromInc ? TREE_TO_INC : 0);
    lo = to;
    hi = from;
  }
  int64_t r = tree_make_view(p, p->desc, flags, lo, hi);
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_tree_sub_map_ii(int64_t o, int64_t from, int64_t to) {
  return jc_tree_sub_map(o, from, 1, to, 0);
}

int64_t jc_tree_head_map_i(int64_t o, int64_t to) {
  return jc_tree_head_map(o, to, 0);
}

int64_t jc_tree_tail_map_i(int64_t o, int64_t from) {
  return jc_tree_tail_map(o, from, 1);
}

int64_t jc_tree_head_map(int64_t o, int64_t to, int32_t toInc) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t inner = tree_wrap_like(o, jc_tree_head_map(target, to, toInc));
    if (locked) wrapper_exit(o);
    return inner;
  }
  if (o == 0) jc_throw_null();
  jc_treemap *p = tree_of(o);
  if (!tree_bound_allowed(p, to, toInc)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "toKey out of range");
  }
  int32_t flags;
  int64_t r;
  if (!p->desc) {
    flags = TREE_HAS_TO | (toInc ? TREE_TO_INC : 0);
    r = tree_make_view(p, p->desc, flags, 0, to);
  } else {
    flags = TREE_HAS_FROM | (toInc ? TREE_FROM_INC : 0);
    r = tree_make_view(p, p->desc, flags, to, 0);
  }
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_tree_tail_map(int64_t o, int64_t from, int32_t fromInc) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t inner = tree_wrap_like(o, jc_tree_tail_map(target, from, fromInc));
    if (locked) wrapper_exit(o);
    return inner;
  }
  if (o == 0) jc_throw_null();
  jc_treemap *p = tree_of(o);
  if (!tree_bound_allowed(p, from, fromInc)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "fromKey out of range");
  }
  int32_t flags;
  int64_t r;
  if (!p->desc) {
    flags = TREE_HAS_FROM | (fromInc ? TREE_FROM_INC : 0);
    r = tree_make_view(p, p->desc, flags, from, 0);
  } else {
    flags = TREE_HAS_TO | (fromInc ? TREE_TO_INC : 0);
    r = tree_make_view(p, p->desc, flags, 0, from);
  }
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_tree_descending_map(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t inner = tree_wrap_like(o, jc_tree_descending_map(target));
    if (locked) wrapper_exit(o);
    return inner;
  }
  if (o == 0) jc_throw_null();
  jc_treemap *t = tree_of(o);
  int32_t flags = t->root != 0 ? t->flags : 0;
  int64_t from = t->root != 0 ? t->from : 0;
  int64_t to = t->root != 0 ? t->to : 0;
  int64_t r = tree_make_view(t, !t->desc, flags, from, to);
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_tree_get(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_tree_get(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  int64_t r = 0;
  if (tree_key_in_range(t, k)) {
    jc_treemap *root = tree_root(t);
    int32_t at = tree_search(root, k);
    r = at >= 0 ? root->vals[at] : 0;
  }
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_tree_get_or(int64_t o, int64_t k, int64_t def) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_tree_get_or(target, k, def);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  int64_t r = def;
  if (tree_key_in_range(t, k)) {
    jc_treemap *root = tree_root(t);
    int32_t at = tree_search(root, k);
    r = at >= 0 ? root->vals[at] : def;
  }
  if (locked) wrapper_exit(o);
  return r;
}

void jc_tree_clear(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    jc_tree_clear(target);
    if (locked) wrapper_exit(o);
    return;
  }
  jc_treemap *t = tree_of(o);
  if (t->root == 0) {
    t->size = 0;
    tree_refresh_all_views(t);
  } else {
    jc_treemap *r = tree_root(t);
    int32_t w = 0;
    for (int32_t i = 0; i < r->size; i++) {
      if (tree_key_in_range(t, r->keys[i])) continue;
      r->keys[w] = r->keys[i];
      r->vals[w] = r->vals[i];
      w++;
    }
    r->size = w;
    tree_refresh_all_views(r);
  }
  if (locked) wrapper_exit(o);
}

int32_t jc_tree_contains(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_tree_contains(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  int32_t r = 0;
  if (tree_key_in_range(t, k)) r = tree_search(tree_root(t), k) >= 0 ? 1 : 0;
  if (locked) wrapper_exit(o);
  return r;
}

static int64_t tree_remove_raw(jc_treemap *r, int64_t k) {
  int32_t at = tree_search(r, k);
  if (at < 0) return 0;
  int64_t old = r->vals[at];
  if (at + 1 < r->size) {
    memmove(r->keys + at, r->keys + at + 1, sizeof(int64_t) * (size_t)(r->size - at - 1));
    memmove(r->vals + at, r->vals + at + 1, sizeof(int64_t) * (size_t)(r->size - at - 1));
  }
  r->size--;
  tree_refresh_all_views(r);
  return old;
}

int64_t jc_tree_remove(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int64_t r = jc_tree_remove(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  int64_t r;
  if (t->root != 0) {
    if (!tree_key_in_range(t, k)) {
      if (locked) wrapper_exit(o);
      return 0;
    }
    r = tree_remove_raw(tree_root(t), k);
  } else {
    r = tree_remove_raw(t, k);
  }
  if (locked) wrapper_exit(o);
  return r;
}

static void tree_require_entry(jc_treemap *t) {
  if (t->size == 0) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "map is empty");
  }
}

int64_t jc_tree_firstKey(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_tree_firstKey(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (is_skipmap_obj(o)) {
    int64_t r = jc_skipmap_firstKey(o);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  tree_require_entry(t);
  int64_t r = t->keys[0];
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_tree_lastKey(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_tree_lastKey(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (is_skipmap_obj(o)) {
    int64_t r = jc_skipmap_lastKey(o);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  tree_require_entry(t);
  int64_t r = t->keys[t->size - 1];
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_doc_tree_floorEntry(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_doc_tree_floorEntry(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  jc_treemap *t = tree_of(o);
  if (!tree_key_in_range(t, k)) { if (locked) wrapper_exit(o); return 0; }
  jc_treemap *root = tree_root(t);
  int32_t at = tree_search(root, k);
  int32_t idx = at >= 0 ? at : -at - 2;
  int64_t r = 0;
  if (idx >= 0 && idx < root->size) r = jc_map_entry_fixed(root->keys[idx], root->vals[idx]);
  if (locked) wrapper_exit(o);
  return r;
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

void jc_treeset_init_coll(int64_t o, int64_t coll) {
  jc_treeset_init(o);
  int64_t l = coll_to_list(coll);
  jc_list *src = (jc_list *)(intptr_t)l;
  for (int32_t i = 0; i < src->size; i++) jc_treeset_add(o, src->elems[i]);
}

void jc_treeset_clear(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    jc_treeset_clear(target);
    if (locked) wrapper_exit(o);
    return;
  }
  jc_map_clear(treeset_map(o));
  if (locked) wrapper_exit(o);
}

int64_t jc_treeset_comparator(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_treeset_comparator(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t m = treeset_map(o);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int64_t r = t->cmp;
  if (locked) wrapper_exit(o);
  return r;
}

int32_t jc_treeset_add(int64_t o, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_treeset_add(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t m = treeset_map(o);
  int32_t had = jc_tree_contains(m, v);
  jc_tree_put(m, v, 1);
  if (locked) wrapper_exit(o);
  return had ? 0 : 1;
}

int32_t jc_treeset_remove(int64_t o, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_treeset_remove(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t m = treeset_map(o);
  if (!jc_tree_contains(m, v)) {
    if (locked) wrapper_exit(o);
    return 0;
  }
  jc_tree_remove(m, v);
  if (locked) wrapper_exit(o);
  return 1;
}

int32_t jc_treeset_contains(int64_t o, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_treeset_contains(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  int32_t r = jc_tree_contains(treeset_map(o), v);
  if (locked) wrapper_exit(o);
  return r;
}

int32_t jc_treeset_size(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_treeset_size(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  int32_t r = jc_map_size(treeset_map(o));
  if (locked) wrapper_exit(o);
  return r;
}

int32_t jc_treeset_isEmpty(int64_t o) { return jc_treeset_size(o) == 0; }

int64_t jc_treeset_iterator(int64_t o) {
  int32_t unmod = wrapper_is_unmod(wrapper_kind(o));
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  int64_t r;
  if (target != o) r = jc_treeset_iterator(target);
  else r = jc_set_iterator(treeset_view(o));
  if (unmod) {
    jc_iter *it = *(jc_iter **)((char *)(intptr_t)r + 8);
    if (it != NULL) it->unmod = 1;
  }
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_treeset_first(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_treeset_first(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t r = jc_tree_firstKey(treeset_map(o));
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_treeset_last(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_treeset_last(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t r = jc_tree_lastKey(treeset_map(o));
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_doc_treeset_lower(int64_t o, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_doc_treeset_lower(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t m = treeset_map(o);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int32_t at = tree_search(t, v);
  int32_t idx = at >= 0 ? at - 1 : -at - 2;
  int64_t r = idx >= 0 && idx < t->size ? t->keys[idx] : 0;
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_doc_treeset_higher(int64_t o, int64_t v) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_doc_treeset_higher(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t m = treeset_map(o);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  int32_t at = tree_search(t, v);
  int32_t idx = at >= 0 ? at + 1 : -at - 1;
  int64_t r = idx >= 0 && idx < t->size ? t->keys[idx] : 0;
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_treeset_to_string(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_treeset_to_string(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t r = jc_set_to_string(treeset_view(o));
  if (locked) wrapper_exit(o);
  return r;
}

/* ------------------------------------------ W4 StringBuilder text editing */

static jc_sb *sb_of(int64_t v) {
  if (v == 0) jc_throw_null();
  return (jc_sb *)(intptr_t)v;
}

static void sb_check_index(jc_sb *b, int32_t at) {
  if (at < 0 || at >= b->len) jc_throw_sioobe_index(at, b->len);
}

static void sb_check_offset(jc_sb *b, int32_t at) {
  if (at < 0 || at > b->len) jc_throw_sioobe_range(at, b->len, b->len);
}

static void sb_check_range(jc_sb *b, int32_t start, int32_t end) {
  if (start < 0 || start > end || end > b->len) {
    jc_throw_sioobe_range(start, end, b->len);
  }
}

void jc_sb_insert_str(int64_t v, int32_t at, int64_t s) {
  jc_sb *b = sb_of(v);
  sb_check_offset(b, at);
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
  sb_check_offset(b, at);
  sb_reserve(b, 1);
  memmove(b->data + at + 1, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  b->data[at] = (uint16_t)c;
  b->len++;
  b->data[b->len] = 0;
}

void jc_sb_delete_range(int64_t v, int32_t start, int32_t end) {
  jc_sb *b = sb_of(v);
  if (end > b->len) end = b->len;
  sb_check_range(b, start, end);
  if (start == end) return;
  memmove(b->data + start, b->data + end, sizeof(uint16_t) * (size_t)(b->len - end));
  b->len -= end - start;
  b->data[b->len] = 0;
}

void jc_sb_delete_char_at(int64_t v, int32_t at) {
  jc_sb *b = sb_of(v);
  sb_check_index(b, at);
  jc_sb_delete_range(v, at, at + 1);
}

void jc_sb_set_char_at(int64_t v, int32_t at, int32_t c) {
  jc_sb *b = sb_of(v);
  sb_check_index(b, at);
  b->data[at] = (uint16_t)c;
}

int32_t jc_sb_char_at(int64_t v, int32_t at) {
  jc_sb *b = sb_of(v);
  sb_check_index(b, at);
  return b->data[at];
}

static int32_t sb_find(jc_sb *b, jc_string *t, int32_t from) {
  if (t == NULL) return -1;
  if (from < 0) from = 0;
  if (t->length == 0) return from > b->len ? b->len : from;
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
  sb_check_index(b, at);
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
  sb_check_range(b, start, end);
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
    char msg[64];
    snprintf(msg, sizeof msg, "String index out of range: %d", n);
    jc_throw_class(jc_class_for_name("java/lang/StringIndexOutOfBoundsException"), msg);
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
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_collections_min(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->elems[list_extreme_index(l, 0, 0)];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_collections_max(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_collections_max(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->elems[list_extreme_index(l, 0, 1)];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_collections_min_cmp(int64_t li, int64_t cmp) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_collections_min_cmp(target, cmp);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->elems[list_extreme_index(l, cmp, 0)];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_collections_max_cmp(int64_t li, int64_t cmp) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_collections_max_cmp(target, cmp);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->elems[list_extreme_index(l, cmp, 1)];
  if (locked) wrapper_exit(li);
  return r;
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
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int64_t r = jc_list_remove_first(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  if (l->size == 0) {
    if (locked) wrapper_exit(li);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  int64_t r = jc_list_remove_at(li, 0);
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_remove_last(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int64_t r = jc_list_remove_last(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  if (l->size == 0) {
    if (locked) wrapper_exit(li);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  int64_t r = jc_list_remove_at(li, l->size - 1);
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_peek_first(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_peek_first(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->size == 0 ? 0 : l->elems[0];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_peek_last(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_peek_last(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->size == 0 ? 0 : l->elems[l->size - 1];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_get_first(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_get_first(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  if (l->size == 0) {
    if (locked) wrapper_exit(li);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  int64_t r = l->elems[0];
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_get_last(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 0, &target);
  if (target != li) {
    int64_t r = jc_list_get_last(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  if (l->size == 0) {
    if (locked) wrapper_exit(li);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "list is empty");
  }
  int64_t r = l->elems[l->size - 1];
  if (locked) wrapper_exit(li);
  return r;
}

void jc_list_push(int64_t li, int64_t v) { jc_list_add_at(li, 0, v); }

int64_t jc_list_poll(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int64_t r = jc_list_poll(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->size == 0 ? 0 : jc_list_remove_at(li, 0);
  if (locked) wrapper_exit(li);
  return r;
}

int64_t jc_list_pop(int64_t li) { return jc_list_remove_first(li); }

int64_t jc_list_poll_last(int64_t li) {
  int64_t target; int32_t locked = wrapper_enter(li, 1, &target);
  if (target != li) {
    int64_t r = jc_list_poll_last(target);
    if (locked) wrapper_exit(li);
    return r;
  }
  jc_list *l = list_of(li);
  int64_t r = l->size == 0 ? 0 : jc_list_remove_at(li, l->size - 1);
  if (locked) wrapper_exit(li);
  return r;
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

#define JC_SK_OBJ 0
#define JC_SK_INT 1
#define JC_SK_LONG 2
#define JC_SK_DOUBLE 3

#define JC_SRC_LIST 0
#define JC_SRC_ARRAY 1
#define JC_SRC_RANGE_I 2
#define JC_SRC_RANGE_L 3
#define JC_SRC_ITERATE 4
#define JC_SRC_GENERATE 5
#define JC_SRC_EMPTY 6
#define JC_SRC_SPLITERATOR 7
#define JC_SRC_CONCAT 8

#define JC_OP_MAP 1
#define JC_OP_FILTER 2
#define JC_OP_PEEK 3
#define JC_OP_FLATMAP 4
#define JC_OP_LIMIT 5
#define JC_OP_SKIP 6
#define JC_OP_TAKEWHILE 7
#define JC_OP_DROPWHILE 8
#define JC_OP_DISTINCT 9
#define JC_OP_SORTED 10
#define JC_OP_BOXED 11
#define JC_OP_CONVERT 12
#define JC_OP_MAPMULTI 13

typedef struct jc_op {
  int32_t kind;
  int32_t from;
  int32_t to;
  int32_t _pad;
  int64_t a;
  int64_t b;
  int64_t c;
  int64_t d;
} jc_op;

typedef struct jc_stream {
  int32_t elem_kind;
  int32_t kind;
  int32_t source;
  int32_t parallel;
  int32_t ordered;
  int32_t linked;
  int32_t consumed;
  int32_t source_closed;
  int64_t src_a;
  int64_t src_b;
  int64_t src_c;
  int64_t src_d;
  jc_op *ops;
  int32_t nops;
  int32_t cap;
  int64_t close_handlers;
  struct jc_stream *root;
} jc_stream;

static jc_stream *stream_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static int64_t new_list_obj(void) {
  jc_object *o = (jc_object *)jc_alloc(g_list_class);
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static int64_t stream_new_map_obj(void) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(m);
  return m;
}

static const char *stream_class_name(int32_t kind) {
  switch (kind) {
    case JC_SK_INT: return "java/util/stream/IntStream";
    case JC_SK_LONG: return "java/util/stream/LongStream";
    case JC_SK_DOUBLE: return "java/util/stream/DoubleStream";
    default: return "java/util/stream/Stream";
  }
}

static void *stream_iface(int64_t obj, const char *iface, const char *name, const char *desc) {
  if (obj == 0) jc_throw_null();
  return jc_itab_lookup(jc_class_of(obj), jc_class_for_name(iface), name, desc);
}

static void stream_fail(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
}

static void stream_throw_nse(void) {
  jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No more elements");
}

static void stream_throw_ise(void) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"),
                 "stream has already been operated upon or closed");
}

static jc_stream *stream_root(jc_stream *s) {
  return s->root != NULL ? s->root : s;
}

static void stream_check_link(jc_stream *s) {
  if (s->linked || s->consumed) stream_throw_ise();
}

static void stream_check_terminal(jc_stream *s) {
  if (s->linked || s->consumed) stream_throw_ise();
  if (stream_root(s)->source_closed) stream_throw_ise();
  s->consumed = 1;
}

/* coll_to_list materialises the elements of the supported sources. */
static int64_t coll_to_list(int64_t coll) {
  if (coll == 0) jc_throw_null();
  int32_t wk = wrapper_kind(coll);
  if (wk != JC_WRAP_NONE) {
    if (wk == JC_WRAP_SYNC_LIST || wk == JC_WRAP_SYNC_SET ||
        wk == JC_WRAP_SYNC_COLL) {
      jc_monitor_enter(wrapper_mutex(coll));
      int64_t r = coll_to_list(wrapper_target_of(coll));
      jc_monitor_exit(wrapper_mutex(coll));
      return r;
    }
    return coll_to_list(wrapper_target_of(coll));
  }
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
  if (strcmp(n, "java/util/Set") == 0 || strcmp(n, "java/util/HashSet") == 0 ||
      strcmp(n, "java/util/LinkedHashSet") == 0 || strcmp(n, "java/util/EnumSet") == 0) {
    jc_iter *it = *(jc_iter **)((char *)(intptr_t)coll + 8);
    if (it == NULL) jc_throw_null();
    int32_t sz = jc_map_size(it->owner);
    jc_map *m = (jc_map *)(intptr_t)it->owner;
    for (int32_t i = 0; i < sz; i++) {
      jc_list_add(out, it->kind == 2 ? make_entry(it->owner, i) : m->keys[i]);
    }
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

static int64_t stream_alloc(int32_t kind) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(stream_class_name(kind)));
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->elem_kind = kind;
  s->kind = kind;
  s->ordered = 1;
  s->root = s;
  *(jc_stream **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

static int64_t stream_from_raw_list(int64_t list, int32_t kind) {
  int64_t o = stream_alloc(kind);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_LIST;
  s->src_a = list;
  return o;
}

int64_t jc_stream_new(int64_t list, int32_t is_int) {
  if (is_int) {
    int64_t raw = new_list_obj();
    jc_list *src = (jc_list *)(intptr_t)list;
    for (int32_t i = 0; i < src->size; i++) {
      int64_t v = jc_unbox(src->elems[i]);
      jc_list_add(raw, (int64_t)(int32_t)v);
    }
    return stream_from_raw_list(raw, JC_SK_INT);
  }
  return stream_from_raw_list(list, JC_SK_OBJ);
}

int64_t jc_stream_source(int64_t coll) {
  return stream_from_raw_list(coll_to_list(coll), JC_SK_OBJ);
}

int64_t jc_stream_source_parallel(int64_t coll) {
  int64_t o = jc_stream_source(coll);
  stream_of(o)->parallel = 1;
  return o;
}

int64_t jc_stream_parallel(int64_t o) { stream_of(o)->parallel = 1; return o; }
int64_t jc_stream_sequential(int64_t o) { stream_of(o)->parallel = 0; return o; }
int32_t jc_stream_isParallel(int64_t o) { return stream_of(o)->parallel; }
int64_t jc_stream_unordered(int64_t o) { stream_of(o)->ordered = 0; return o; }

int64_t jc_stream_of_obj(int64_t v) {
  int64_t list = new_list_obj();
  jc_list_add(list, v);
  return stream_from_raw_list(list, JC_SK_OBJ);
}

int64_t jc_stream_of_nullable(int64_t v) {
  if (v == 0) {
    int64_t o = stream_alloc(JC_SK_OBJ);
    stream_of(o)->source = JC_SRC_EMPTY;
    return o;
  }
  return jc_stream_of_obj(v);
}

int64_t jc_stream_of_array_range(int64_t arr, int32_t from, int32_t to, int32_t kind) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from < 0 || to > a->length || from > to) {
    jc_throw_class(jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException"), "stream range");
  }
  int64_t list = new_list_obj();
  for (int32_t i = from; i < to; i++) {
    char *p = a->data + (size_t)i * (size_t)a->elem_size;
    int64_t v;
    switch (kind) {
      case JC_SK_INT: v = (int64_t)*(int32_t *)p; break;
      case JC_SK_LONG: v = *(int64_t *)p; break;
      case JC_SK_DOUBLE: v = *(int64_t *)p; break;
      default: v = *(int64_t *)p; break;
    }
    jc_list_add(list, v);
  }
  return stream_from_raw_list(list, kind);
}

int64_t jc_stream_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t list = new_list_obj();
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) jc_list_add(list, elems[i]);
  return stream_from_raw_list(list, JC_SK_OBJ);
}

int64_t jc_intstream_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t *data = (int32_t *)a->data;
  int64_t list = new_list_obj();
  for (int32_t i = 0; i < a->length; i++) jc_list_add(list, (int64_t)data[i]);
  return stream_from_raw_list(list, JC_SK_INT);
}

int64_t jc_longstream_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *data = (int64_t *)a->data;
  int64_t list = new_list_obj();
  for (int32_t i = 0; i < a->length; i++) jc_list_add(list, data[i]);
  return stream_from_raw_list(list, JC_SK_LONG);
}

int64_t jc_doublestream_of_array(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *data = (int64_t *)a->data;
  int64_t list = new_list_obj();
  for (int32_t i = 0; i < a->length; i++) jc_list_add(list, data[i]);
  return stream_from_raw_list(list, JC_SK_DOUBLE);
}

int64_t jc_stream_of_int(int32_t v) {
  int64_t list = new_list_obj();
  jc_list_add(list, (int64_t)v);
  return stream_from_raw_list(list, JC_SK_INT);
}
int64_t jc_stream_of_long(int64_t v) {
  int64_t list = new_list_obj();
  jc_list_add(list, v);
  return stream_from_raw_list(list, JC_SK_LONG);
}
int64_t jc_stream_of_double(int64_t bits) {
  int64_t list = new_list_obj();
  jc_list_add(list, bits);
  return stream_from_raw_list(list, JC_SK_DOUBLE);
}

int64_t jc_stream_empty(int32_t kind) {
  int64_t o = stream_alloc(kind);
  stream_of(o)->source = JC_SRC_EMPTY;
  return o;
}

int64_t jc_intstream_range(int32_t from, int32_t to, int32_t closed) {
  int64_t o = stream_alloc(JC_SK_INT);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_RANGE_I;
  int64_t count = 0;
  if (closed) {
    if (to >= from) count = (int64_t)to - (int64_t)from + 1;
  } else {
    if (to > from) count = (int64_t)to - (int64_t)from;
  }
  s->src_a = (int64_t)from;
  s->src_b = count;
  return o;
}

int64_t jc_longstream_range(int64_t from, int64_t to, int32_t closed) {
  int64_t o = stream_alloc(JC_SK_LONG);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_RANGE_L;
  uint64_t count = 0;
  if (closed) {
    if (to >= from) count = (uint64_t)to - (uint64_t)from + 1ULL;
  } else {
    if (to > from) count = (uint64_t)to - (uint64_t)from;
  }
  s->src_a = from;
  s->src_b = (int64_t)count;
  return o;
}

int64_t jc_stream_iterate(int32_t kind, int64_t seed, int64_t pred, int64_t fn) {
  if (fn == 0) jc_throw_null();
  int64_t o = stream_alloc(kind);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_ITERATE;
  s->src_a = seed;
  s->src_b = fn;
  s->src_c = pred;
  return o;
}

int64_t jc_stream_iterate_obj(int64_t seed, int64_t fn) { return jc_stream_iterate(JC_SK_OBJ, seed, 0, fn); }
int64_t jc_stream_iterate_obj_pred(int64_t seed, int64_t pred, int64_t fn) { return jc_stream_iterate(JC_SK_OBJ, seed, pred, fn); }
int64_t jc_intstream_iterate(int32_t seed, int64_t fn) { return jc_stream_iterate(JC_SK_INT, (int64_t)seed, 0, fn); }
int64_t jc_intstream_iterate_pred(int32_t seed, int64_t pred, int64_t fn) { return jc_stream_iterate(JC_SK_INT, (int64_t)seed, pred, fn); }
int64_t jc_longstream_iterate(int64_t seed, int64_t fn) { return jc_stream_iterate(JC_SK_LONG, seed, 0, fn); }
int64_t jc_longstream_iterate_pred(int64_t seed, int64_t pred, int64_t fn) { return jc_stream_iterate(JC_SK_LONG, seed, pred, fn); }
int64_t jc_doublestream_iterate(int64_t seed, int64_t fn) { return jc_stream_iterate(JC_SK_DOUBLE, seed, 0, fn); }
int64_t jc_doublestream_iterate_pred(int64_t seed, int64_t pred, int64_t fn) { return jc_stream_iterate(JC_SK_DOUBLE, seed, pred, fn); }

int64_t jc_stream_generate(int32_t kind, int64_t supplier) {
  if (supplier == 0) jc_throw_null();
  int64_t o = stream_alloc(kind);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_GENERATE;
  s->src_a = supplier;
  return o;
}
int64_t jc_stream_generate_obj(int64_t supplier) { return jc_stream_generate(JC_SK_OBJ, supplier); }
int64_t jc_intstream_generate(int64_t supplier) { return jc_stream_generate(JC_SK_INT, supplier); }
int64_t jc_longstream_generate(int64_t supplier) { return jc_stream_generate(JC_SK_LONG, supplier); }
int64_t jc_doublestream_generate(int64_t supplier) { return jc_stream_generate(JC_SK_DOUBLE, supplier); }

int64_t jc_stream_concat(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  jc_stream *sa = stream_of(a);
  jc_stream *sb = stream_of(b);
  if (sa->kind != sb->kind) stream_fail("concat stream types differ");
  int64_t o = stream_alloc(sa->kind);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_CONCAT;
  s->src_a = a;
  s->src_b = b;
  s->parallel = sa->parallel || sb->parallel;
  return o;
}

static int64_t stream_add_op(int64_t o, int32_t opkind, int32_t to_kind, int64_t a, int64_t b, int64_t c) {
  jc_stream *old = stream_of(o);
  stream_check_link(old);
  old->linked = 1;
  int32_t target = to_kind < 0 ? old->kind : to_kind;
  int64_t out = stream_alloc(target);
  jc_stream *s = stream_of(out);
  s->elem_kind = old->elem_kind;
  s->source = old->source;
  s->src_a = old->src_a; s->src_b = old->src_b; s->src_c = old->src_c; s->src_d = old->src_d;
  s->parallel = old->parallel;
  s->ordered = old->ordered;
  s->root = stream_root(old);
  s->nops = old->nops + 1;
  s->cap = s->nops;
  s->ops = (jc_op *)GC_MALLOC(sizeof(jc_op) * (size_t)s->cap);
  if (old->nops > 0) memcpy(s->ops, old->ops, sizeof(jc_op) * (size_t)old->nops);
  jc_op *op = &s->ops[old->nops];
  memset(op, 0, sizeof *op);
  op->kind = opkind;
  op->from = old->kind;
  op->to = target;
  op->a = a; op->b = b; op->c = c;
  return out;
}

int64_t jc_stream_map(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAP, -1, fn, 0, 0);
}
int64_t jc_stream_mapToObj(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAP, JC_SK_OBJ, fn, 0, 0);
}
int64_t jc_stream_mapToInt(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAP, JC_SK_INT, fn, 0, 0);
}
int64_t jc_stream_mapToLong(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAP, JC_SK_LONG, fn, 0, 0);
}
int64_t jc_stream_mapToDouble(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAP, JC_SK_DOUBLE, fn, 0, 0);
}
int64_t jc_stream_filter(int64_t o, int64_t pred) {
  if (pred == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_FILTER, -1, pred, 0, 0);
}
int64_t jc_stream_peek(int64_t o, int64_t cons) {
  if (cons == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_PEEK, -1, cons, 0, 0);
}
int64_t jc_stream_flatMap(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_FLATMAP, -1, fn, 0, 0);
}
int64_t jc_stream_flatMapToInt(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_FLATMAP, JC_SK_INT, fn, 0, 0);
}
int64_t jc_stream_flatMapToLong(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_FLATMAP, JC_SK_LONG, fn, 0, 0);
}
int64_t jc_stream_flatMapToDouble(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_FLATMAP, JC_SK_DOUBLE, fn, 0, 0);
}
int64_t jc_stream_limit(int64_t o, int64_t n) {
  if (n < 0) stream_fail("maxSize must be non-negative");
  return stream_add_op(o, JC_OP_LIMIT, -1, n, 0, 0);
}
int64_t jc_stream_skip(int64_t o, int64_t n) {
  if (n < 0) stream_fail("n must be non-negative");
  return stream_add_op(o, JC_OP_SKIP, -1, n, 0, 0);
}
int64_t jc_stream_takeWhile(int64_t o, int64_t pred) {
  if (pred == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_TAKEWHILE, -1, pred, 0, 0);
}
int64_t jc_stream_dropWhile(int64_t o, int64_t pred) {
  if (pred == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_DROPWHILE, -1, pred, 0, 0);
}
int64_t jc_stream_distinct(int64_t o) {
  return stream_add_op(o, JC_OP_DISTINCT, -1, 0, 0, 0);
}
int64_t jc_stream_sorted(int64_t o) {
  return stream_add_op(o, JC_OP_SORTED, -1, 0, 0, 0);
}
int64_t jc_stream_sorted_cmp(int64_t o, int64_t cmp) {
  if (cmp == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_SORTED, -1, cmp, 0, 0);
}
int64_t jc_stream_mapMulti(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAPMULTI, -1, fn, 0, 0);
}
int64_t jc_stream_mapMultiToInt(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAPMULTI, JC_SK_INT, fn, 0, 0);
}
int64_t jc_stream_mapMultiToLong(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAPMULTI, JC_SK_LONG, fn, 0, 0);
}
int64_t jc_stream_mapMultiToDouble(int64_t o, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return stream_add_op(o, JC_OP_MAPMULTI, JC_SK_DOUBLE, fn, 0, 0);
}
int64_t jc_stream_boxed(int64_t o) {
  jc_stream *s = stream_of(o);
  if (s->kind == JC_SK_OBJ) return o;
  return stream_add_op(o, JC_OP_BOXED, JC_SK_OBJ, 0, 0, 0);
}
int64_t jc_stream_as_long(int64_t o) {
  return stream_add_op(o, JC_OP_CONVERT, JC_SK_LONG, 0, 0, 0);
}
int64_t jc_stream_as_double(int64_t o) {
  return stream_add_op(o, JC_OP_CONVERT, JC_SK_DOUBLE, 0, 0, 0);
}

/* ------------------------------------------------------------ value helpers */

static int32_t stream_d_nan(int64_t bits) {
  return isnan(d_of_bits(bits));
}
static int64_t stream_canon_double(int64_t bits) {
  return stream_d_nan(bits) ? 0x7ff8000000000000LL : bits;
}

static int32_t stream_val_eq(int32_t kind, int64_t a, int64_t b) {
  switch (kind) {
    case JC_SK_INT: return (int32_t)a == (int32_t)b;
    case JC_SK_LONG: return a == b;
    case JC_SK_DOUBLE: return stream_canon_double(a) == stream_canon_double(b);
    default:
      if (a == b) return 1;
      if (a == 0 || b == 0) return 0;
      return jc_obj_equals(a, b) != 0;
  }
}

static int32_t stream_cmp_raw(int32_t kind, int64_t a, int64_t b) {
  switch (kind) {
    case JC_SK_INT: {
      int32_t x = (int32_t)a, y = (int32_t)b;
      return x < y ? -1 : (x > y ? 1 : 0);
    }
    case JC_SK_LONG:
      return a < b ? -1 : (a > b ? 1 : 0);
    case JC_SK_DOUBLE: {
      double x = d_of_bits(a), y = d_of_bits(b);
      if (isnan(x) || isnan(y)) {
        if (isnan(x) && isnan(y)) return 0;
        return isnan(x) ? 1 : -1;
      }
      if (x == y) {
        if (x == 0.0) {
          int32_t sx = (a < 0) ? 1 : 0, sy = (b < 0) ? 1 : 0;
          return sx == sy ? 0 : (sx ? -1 : 1);
        }
        return 0;
      }
      return x < y ? -1 : 1;
    }
    default:
      return natural_compare(a, b);
  }
}

typedef struct stream_sort_ctx {
  int32_t kind;
  int64_t cmp;
  void *call;
} stream_sort_ctx;

static int32_t stream_sort_cmp(stream_sort_ctx *c, int64_t a, int64_t b) {
  if (c->cmp != 0 && c->kind == JC_SK_OBJ) {
    return ((int32_t (*)(int64_t, int64_t, int64_t))c->call)(c->cmp, a, b);
  }
  return stream_cmp_raw(c->kind, a, b);
}

static void stream_sort_list(jc_list *l, stream_sort_ctx *c) {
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
        if (stream_sort_cmp(c, src[right], src[left]) < 0) tmp[k++] = src[right++];
        else tmp[k++] = src[left++];
      }
      while (left < mid) tmp[k++] = src[left++];
      while (right < hi) tmp[k++] = src[right++];
    }
    memcpy(src, tmp, sizeof(int64_t) * (size_t)n);
  }
}

static int64_t stream_call_obj(int64_t fn, int64_t arg) {
  void *p = stream_iface(fn, "java/util/function/Function", "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, arg);
}
static int32_t stream_call_test_obj(int64_t fn, int64_t arg) {
  void *p = stream_iface(fn, "java/util/function/Predicate", "test", "(Ljava/lang/Object;)Z");
  return ((int32_t (*)(int64_t, int64_t))p)(fn, arg);
}
static void stream_call_accept_obj(int64_t fn, int64_t arg) {
  void *p = stream_iface(fn, "java/util/function/Consumer", "accept", "(Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t))p)(fn, arg);
}

static int64_t stream_call_map_fn(int32_t from, int32_t to, int64_t fn, int64_t v) {
  if (fn == 0) jc_throw_null();
  if (from == JC_SK_OBJ) {
    if (to == JC_SK_OBJ) return stream_call_obj(fn, v);
    if (to == JC_SK_INT) {
      void *p = stream_iface(fn, "java/util/function/ToIntFunction", "applyAsInt", "(Ljava/lang/Object;)I");
      return (int64_t)(int32_t)((int32_t (*)(int64_t, int64_t))p)(fn, v);
    }
    if (to == JC_SK_LONG) {
      void *p = stream_iface(fn, "java/util/function/ToLongFunction", "applyAsLong", "(Ljava/lang/Object;)J");
      return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
    }
    void *p = stream_iface(fn, "java/util/function/ToDoubleFunction", "applyAsDouble", "(Ljava/lang/Object;)D");
    return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
  }
  if (from == JC_SK_INT) {
    if (to == JC_SK_OBJ) {
      void *p = stream_iface(fn, "java/util/function/IntFunction", "apply", "(I)Ljava/lang/Object;");
      return ((int64_t (*)(int64_t, int32_t))p)(fn, (int32_t)v);
    }
    if (to == JC_SK_INT) {
      void *p = stream_iface(fn, "java/util/function/IntUnaryOperator", "applyAsInt", "(I)I");
      return (int64_t)(int32_t)((int32_t (*)(int64_t, int32_t))p)(fn, (int32_t)v);
    }
    if (to == JC_SK_LONG) {
      void *p = stream_iface(fn, "java/util/function/IntToLongFunction", "applyAsLong", "(I)J");
      return ((int64_t (*)(int64_t, int32_t))p)(fn, (int32_t)v);
    }
    void *p = stream_iface(fn, "java/util/function/IntToDoubleFunction", "applyAsDouble", "(I)D");
    return ((int64_t (*)(int64_t, int32_t))p)(fn, (int32_t)v);
  }
  if (from == JC_SK_LONG) {
    if (to == JC_SK_OBJ) {
      void *p = stream_iface(fn, "java/util/function/LongFunction", "apply", "(J)Ljava/lang/Object;");
      return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
    }
    if (to == JC_SK_INT) {
      void *p = stream_iface(fn, "java/util/function/LongToIntFunction", "applyAsInt", "(J)I");
      return (int64_t)(int32_t)((int32_t (*)(int64_t, int64_t))p)(fn, v);
    }
    if (to == JC_SK_LONG) {
      void *p = stream_iface(fn, "java/util/function/LongUnaryOperator", "applyAsLong", "(J)J");
      return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
    }
    void *p = stream_iface(fn, "java/util/function/LongToDoubleFunction", "applyAsDouble", "(J)D");
    return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
  }
  /* DOUBLE source */
  if (to == JC_SK_OBJ) {
    void *p = stream_iface(fn, "java/util/function/DoubleFunction", "apply", "(D)Ljava/lang/Object;");
    return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
  }
  if (to == JC_SK_INT) {
    void *p = stream_iface(fn, "java/util/function/DoubleToIntFunction", "applyAsInt", "(D)I");
    return (int64_t)(int32_t)((int32_t (*)(int64_t, int64_t))p)(fn, v);
  }
  if (to == JC_SK_LONG) {
    void *p = stream_iface(fn, "java/util/function/DoubleToLongFunction", "applyAsLong", "(D)J");
    return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
  }
  void *p = stream_iface(fn, "java/util/function/DoubleUnaryOperator", "applyAsDouble", "(D)D");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
}

static int32_t stream_call_pred(int32_t kind, int64_t fn, int64_t v) {
  if (fn == 0) jc_throw_null();
  switch (kind) {
    case JC_SK_INT: {
      void *p = stream_iface(fn, "java/util/function/IntPredicate", "test", "(I)Z");
      return ((int32_t (*)(int64_t, int32_t))p)(fn, (int32_t)v);
    }
    case JC_SK_LONG: {
      void *p = stream_iface(fn, "java/util/function/LongPredicate", "test", "(J)Z");
      return ((int32_t (*)(int64_t, int64_t))p)(fn, v);
    }
    case JC_SK_DOUBLE: {
      void *p = stream_iface(fn, "java/util/function/DoublePredicate", "test", "(D)Z");
      return ((int32_t (*)(int64_t, int64_t))p)(fn, v);
    }
    default: return stream_call_test_obj(fn, v);
  }
}

static void stream_call_consumer(int32_t kind, int64_t fn, int64_t v) {
  if (fn == 0) jc_throw_null();
  switch (kind) {
    case JC_SK_INT: {
      void *p = stream_iface(fn, "java/util/function/IntConsumer", "accept", "(I)V");
      ((void (*)(int64_t, int32_t))p)(fn, (int32_t)v);
      break;
    }
    case JC_SK_LONG: {
      void *p = stream_iface(fn, "java/util/function/LongConsumer", "accept", "(J)V");
      ((void (*)(int64_t, int64_t))p)(fn, v);
      break;
    }
    case JC_SK_DOUBLE: {
      void *p = stream_iface(fn, "java/util/function/DoubleConsumer", "accept", "(D)V");
      ((void (*)(int64_t, int64_t))p)(fn, v);
      break;
    }
    default: stream_call_accept_obj(fn, v); break;
  }
}

static int64_t stream_call_flat(int32_t from, int64_t fn, int64_t v) {
  if (fn == 0) jc_throw_null();
  switch (from) {
    case JC_SK_INT: {
      void *p = stream_iface(fn, "java/util/function/IntFunction", "apply", "(I)Ljava/lang/Object;");
      return ((int64_t (*)(int64_t, int32_t))p)(fn, (int32_t)v);
    }
    case JC_SK_LONG: {
      void *p = stream_iface(fn, "java/util/function/LongFunction", "apply", "(J)Ljava/lang/Object;");
      return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
    }
    case JC_SK_DOUBLE: {
      void *p = stream_iface(fn, "java/util/function/DoubleFunction", "apply", "(D)Ljava/lang/Object;");
      return ((int64_t (*)(int64_t, int64_t))p)(fn, v);
    }
    default: return stream_call_obj(fn, v);
  }
}

static int64_t stream_call_supplier(int32_t kind, int64_t fn) {
  if (fn == 0) jc_throw_null();
  switch (kind) {
    case JC_SK_INT: {
      void *p = stream_iface(fn, "java/util/function/IntSupplier", "getAsInt", "()I");
      return (int64_t)(int32_t)((int32_t (*)(int64_t))p)(fn);
    }
    case JC_SK_LONG: {
      void *p = stream_iface(fn, "java/util/function/LongSupplier", "getAsLong", "()J");
      return ((int64_t (*)(int64_t))p)(fn);
    }
    case JC_SK_DOUBLE: {
      void *p = stream_iface(fn, "java/util/function/DoubleSupplier", "getAsDouble", "()D");
      return ((int64_t (*)(int64_t))p)(fn);
    }
    default: {
      void *p = stream_iface(fn, "java/util/function/Supplier", "get", "()Ljava/lang/Object;");
      return ((int64_t (*)(int64_t))p)(fn);
    }
  }
}

static int64_t stream_box_raw(int32_t kind, int64_t v) {
  switch (kind) {
    case JC_SK_INT: return jc_box(g_integer, (int64_t)(int32_t)v);
    case JC_SK_LONG: return jc_box(g_long, v);
    case JC_SK_DOUBLE: return jc_box(g_doublebox, v);
    default: return v;
  }
}

static int64_t stream_convert_raw(int32_t from, int32_t to, int64_t v) {
  if (from == to) return v;
  if (to == JC_SK_OBJ) return stream_box_raw(from, v);
  if (to == JC_SK_DOUBLE) {
    if (from == JC_SK_INT) return bits_of_d((double)(int32_t)v);
    if (from == JC_SK_LONG) return bits_of_d((double)v);
    return v;
  }
  if (to == JC_SK_LONG) {
    if (from == JC_SK_INT) return (int64_t)(int32_t)v;
    if (from == JC_SK_DOUBLE) return (int64_t)d_of_bits(v);
    return v;
  }
  if (to == JC_SK_INT) {
    if (from == JC_SK_LONG) return (int64_t)(int32_t)v;
    if (from == JC_SK_DOUBLE) return (int64_t)(int32_t)d_of_bits(v);
    return v;
  }
  return v;
}

/* ------------------------------------------------------------ stream eval */

typedef struct jc_eval {
  jc_stream *stream;
  jc_op *op;
  struct jc_eval *up;
  struct jc_eval *child;
  struct jc_eval *child2;
  int32_t kind;      /* output kind of this node */
  int32_t in_kind;   /* input kind for op nodes */
  int32_t done;
  int32_t flags;
  int32_t src_kind;
  int32_t _pad;
  int64_t idx;
  int64_t end;
  int64_t cur;
  int64_t aux;
  int64_t obj;
  int64_t buf;
  int32_t pos;
  int32_t _pad2;
  int64_t state;
  int64_t sink;
} jc_eval;

static int32_t eval_next(jc_eval *n, int64_t *out);
static void stream_biaccept(int64_t fn, int64_t a, int64_t b);
void jc_stream_close(int64_t o);

static int32_t spliterator_pull_raw(int64_t spl, int32_t kind, int64_t *out);
static int64_t spliterator_new_obj(int32_t kind, int64_t source, int64_t pos, int64_t end,
                                    int32_t chars, int32_t mode, int64_t cmp);
static int64_t stream_drain_raw(int64_t o, int64_t start, int64_t end, int64_t spl_override, int32_t has_override);

typedef struct jc_msink {
  int32_t kind;
  int32_t _pad;
  int64_t list;
} jc_msink;

static jc_msink *msink_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(jc_msink **)((char *)(intptr_t)o + 8);
}
int64_t jc_msink_new(int32_t kind) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/MapMultiSink"));
  jc_msink *s = (jc_msink *)GC_MALLOC(sizeof(jc_msink));
  memset(s, 0, sizeof *s);
  s->kind = kind;
  s->list = new_list_obj();
  *(jc_msink **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}
int64_t jc_msink_list(int64_t o) { return msink_of(o)->list; }
void jc_mmsink_accept_obj(int64_t o, int64_t v) { jc_list_add(msink_of(o)->list, v); }
void jc_mmsink_accept_int(int64_t o, int32_t v) { jc_list_add(msink_of(o)->list, (int64_t)v); }
void jc_mmsink_accept_long(int64_t o, int64_t v) { jc_list_add(msink_of(o)->list, v); }
void jc_mmsink_accept_double(int64_t o, int64_t v) { jc_list_add(msink_of(o)->list, v); }

static jc_eval *eval_build_stream(jc_stream *s, int64_t start, int64_t end,
                                  int64_t spl_override, int32_t has_override) {
  jc_eval *src = (jc_eval *)GC_MALLOC(sizeof(jc_eval));
  memset(src, 0, sizeof *src);
  src->stream = s;
  src->src_kind = s->source;
  src->kind = s->elem_kind;
  src->idx = start;
  src->end = end;

  switch (s->source) {
    case JC_SRC_LIST: {
      jc_list *l = (jc_list *)(intptr_t)s->src_a;
      if (end < 0 || end > l->size) src->end = l->size;
      if (src->idx < 0) src->idx = 0;
      break;
    }
    case JC_SRC_ARRAY: {
      jc_array *a = (jc_array *)(intptr_t)s->src_a;
      if (end < 0 || end > a->length) src->end = a->length;
      if (src->idx < 0) src->idx = 0;
      break;
    }
    case JC_SRC_RANGE_I:
    case JC_SRC_RANGE_L: {
      int64_t count = s->src_b;
      if (end < 0 || end > count) src->end = count;
      if (src->idx < 0) src->idx = 0;
      src->cur = s->src_a;
      break;
    }
    case JC_SRC_ITERATE:
      src->cur = s->src_a;
      src->end = -1;
      break;
    case JC_SRC_GENERATE:
      src->end = -1;
      break;
    case JC_SRC_EMPTY:
      src->done = 1;
      break;
    case JC_SRC_SPLITERATOR:
      src->obj = has_override ? spl_override : s->src_a;
      break;
    case JC_SRC_CONCAT:
      src->child = NULL;
      src->child2 = NULL;
      break;
    default:
      src->done = 1;
      break;
  }

  jc_eval *node = src;
  int32_t cur_kind = s->elem_kind;
  for (int32_t i = 0; i < s->nops; i++) {
    jc_op *op = &s->ops[i];
    jc_eval *n = (jc_eval *)GC_MALLOC(sizeof(jc_eval));
    memset(n, 0, sizeof *n);
    n->stream = s;
    n->op = op;
    n->up = node;
    n->in_kind = cur_kind;
    n->kind = op->to;
    if (op->kind == JC_OP_LIMIT || op->kind == JC_OP_SKIP) n->state = op->a;
    if (op->kind == JC_OP_DROPWHILE) n->flags = 1;
    cur_kind = op->to;
    node = n;
  }
  return node;
}

static jc_eval *eval_build(jc_stream *s) {
  return eval_build_stream(s, 0, -1, 0, 0);
}

static int32_t eval_next_src(jc_eval *n, int64_t *out) {
  jc_stream *s = n->stream;
  switch (n->src_kind) {
    case JC_SRC_LIST: {
      if (n->done || n->idx >= n->end) return 0;
      jc_list *l = (jc_list *)(intptr_t)s->src_a;
      *out = l->elems[n->idx++];
      return 1;
    }
    case JC_SRC_ARRAY: {
      if (n->done || n->idx >= n->end) return 0;
      jc_array *a = (jc_array *)(intptr_t)s->src_a;
      char *p = a->data + (size_t)n->idx * (size_t)a->elem_size;
      switch (n->kind) {
        case JC_SK_INT: *out = (int64_t)*(int32_t *)p; break;
        case JC_SK_LONG: *out = *(int64_t *)p; break;
        case JC_SK_DOUBLE: *out = *(int64_t *)p; break;
        default: *out = *(int64_t *)p; break;
      }
      n->idx++;
      return 1;
    }
    case JC_SRC_RANGE_I: {
      if (n->idx >= n->end) return 0;
      *out = (int64_t)(int32_t)((int64_t)(int32_t)s->src_a + n->idx);
      n->idx++;
      return 1;
    }
    case JC_SRC_RANGE_L: {
      if (n->idx >= n->end) return 0;
      *out = (int64_t)((uint64_t)s->src_a + (uint64_t)n->idx);
      n->idx++;
      return 1;
    }
    case JC_SRC_ITERATE: {
      if (s->src_c != 0 && !stream_call_pred(n->kind, s->src_c, n->cur)) {
        n->done = 1;
        return 0;
      }
      *out = n->cur;
      n->cur = stream_call_map_fn(n->kind, n->kind, s->src_b, n->cur);
      return 1;
    }
    case JC_SRC_GENERATE: {
      *out = stream_call_supplier(n->kind, s->src_a);
      return 1;
    }
    case JC_SRC_EMPTY:
      return 0;
    case JC_SRC_SPLITERATOR: {
      return spliterator_pull_raw(n->obj, n->kind, out);
    }
    case JC_SRC_CONCAT: {
      if (n->child == NULL) {
        n->child = eval_build(stream_of(s->src_a));
      }
      if (eval_next(n->child, out)) return 1;
      if (n->child2 == NULL) {
        n->child2 = eval_build(stream_of(s->src_b));
      }
      return eval_next(n->child2, out);
    }
    default:
      return 0;
  }
}

static int32_t eval_next(jc_eval *n, int64_t *out) {
  if (n->op == NULL) return eval_next_src(n, out);
  jc_op *op = n->op;
  switch (op->kind) {
    case JC_OP_MAP: {
      int64_t v;
      if (!eval_next(n->up, &v)) return 0;
      *out = stream_call_map_fn(op->from, op->to, op->a, v);
      return 1;
    }
    case JC_OP_FILTER: {
      for (;;) {
        int64_t v;
        if (!eval_next(n->up, &v)) return 0;
        if (stream_call_pred(op->from, op->a, v)) { *out = v; return 1; }
      }
    }
    case JC_OP_PEEK: {
      int64_t v;
      if (!eval_next(n->up, &v)) return 0;
      stream_call_consumer(op->from, op->a, v);
      *out = v;
      return 1;
    }
    case JC_OP_LIMIT: {
      if (n->state <= 0) return 0;
      int64_t v;
      if (!eval_next(n->up, &v)) return 0;
      n->state--;
      *out = v;
      return 1;
    }
    case JC_OP_SKIP: {
      while (n->state > 0) {
        int64_t v;
        if (!eval_next(n->up, &v)) return 0;
        n->state--;
      }
      return eval_next(n->up, out);
    }
    case JC_OP_TAKEWHILE: {
      if (n->flags) return 0;
      int64_t v;
      if (!eval_next(n->up, &v)) return 0;
      if (!stream_call_pred(op->from, op->a, v)) { n->flags = 1; return 0; }
      *out = v;
      return 1;
    }
    case JC_OP_DROPWHILE: {
      for (;;) {
        int64_t v;
        if (!eval_next(n->up, &v)) return 0;
        if (n->flags) {
          if (stream_call_pred(op->from, op->a, v)) continue;
          n->flags = 0;
        }
        *out = v;
        return 1;
      }
    }
    case JC_OP_DISTINCT: {
      if (n->buf == 0) n->buf = new_list_obj();
      jc_list *seen = (jc_list *)(intptr_t)n->buf;
      for (;;) {
        int64_t v;
        if (!eval_next(n->up, &v)) return 0;
        int32_t dup = 0;
        for (int32_t i = 0; i < seen->size; i++) {
          if (stream_val_eq(op->from, seen->elems[i], v)) { dup = 1; break; }
        }
        if (dup) continue;
        jc_list_add(n->buf, v);
        *out = v;
        return 1;
      }
    }
    case JC_OP_SORTED: {
      if (n->state == 0) {
        int64_t list = new_list_obj();
        for (;;) {
          int64_t v;
          if (!eval_next(n->up, &v)) break;
          jc_list_add(list, v);
        }
        stream_sort_ctx c;
        c.kind = op->from;
        c.cmp = op->a;
        c.call = NULL;
        if (op->a != 0 && op->from == JC_SK_OBJ) {
          c.call = stream_iface(op->a, "java/util/Comparator", "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
        }
        stream_sort_list((jc_list *)(intptr_t)list, &c);
        n->buf = list;
        n->pos = 0;
        n->state = 1;
      }
      jc_list *l = (jc_list *)(intptr_t)n->buf;
      if (n->pos >= l->size) return 0;
      *out = l->elems[n->pos++];
      return 1;
    }
    case JC_OP_BOXED: {
      int64_t v;
      if (!eval_next(n->up, &v)) return 0;
      *out = stream_box_raw(op->from, v);
      return 1;
    }
    case JC_OP_CONVERT: {
      int64_t v;
      if (!eval_next(n->up, &v)) return 0;
      *out = stream_convert_raw(op->from, op->to, v);
      return 1;
    }
    case JC_OP_MAPMULTI: {
      if (n->buf != 0) {
        jc_list *bl = (jc_list *)(intptr_t)n->buf;
        if (n->pos < bl->size) { *out = bl->elems[n->pos++]; return 1; }
        n->buf = 0; n->pos = 0;
      }
      for (;;) {
        int64_t in;
        if (!eval_next(n->up, &in)) return 0;
        int64_t sink = jc_msink_new(op->to);
        jc_list *sl = (jc_list *)(intptr_t)jc_msink_list(sink);
        if (op->from == JC_SK_OBJ) {
          stream_biaccept(op->a, in, sink);
        } else if (op->from == JC_SK_INT) {
          void *p = stream_iface(op->a, "java/util/stream/IntStream$IntMapMultiConsumer",
                                 "accept", "(ILjava/util/function/IntConsumer;)V");
          ((void (*)(int64_t, int32_t, int64_t))p)(op->a, (int32_t)in, sink);
        } else if (op->from == JC_SK_LONG) {
          void *p = stream_iface(op->a, "java/util/stream/LongStream$LongMapMultiConsumer",
                                 "accept", "(JLjava/util/function/LongConsumer;)V");
          ((void (*)(int64_t, int64_t, int64_t))p)(op->a, in, sink);
        } else {
          void *p = stream_iface(op->a, "java/util/stream/DoubleStream$DoubleMapMultiConsumer",
                                 "accept", "(DLjava/util/function/DoubleConsumer;)V");
          ((void (*)(int64_t, int64_t, int64_t))p)(op->a, in, sink);
        }
        if (sl->size > 0) {
          n->buf = (int64_t)(intptr_t)sl;
          n->pos = 1;
          *out = sl->elems[0];
          return 1;
        }
      }
    }
    case JC_OP_FLATMAP: {
      for (;;) {
        if (n->child != NULL) {
          int64_t v;
          if (eval_next(n->child, &v)) {
            *out = stream_convert_raw(n->child->kind, op->to, v);
            return 1;
          }
          n->child = NULL;
          int64_t sub_obj = n->obj;
          n->obj = 0;
          if (sub_obj != 0) jc_stream_close(sub_obj);
        }
        int64_t in;
        if (!eval_next(n->up, &in)) return 0;
        int64_t sub = stream_call_flat(op->from, op->a, in);
        if (sub == 0) continue;
        jc_stream *ss = stream_of(sub);
        /* The mapper result is consumed and closed by flatMap just like a
           try-with-resources stream; reject reused, linked or closed streams. */
        if (ss->linked || ss->consumed || stream_root(ss)->source_closed) {
          jc_stream_close(sub);
          stream_throw_ise();
        }
        ss->consumed = 1;
        n->child = eval_build(ss);
        n->obj = sub;
      }
    }
    default:
      return 0;
  }
}

static int64_t stream_drain_raw(int64_t o, int64_t start, int64_t end,
                                int64_t spl_override, int32_t has_override) {
  jc_stream *s = stream_of(o);
  jc_eval *ev = eval_build_stream(s, start, end, spl_override, has_override);
  int64_t list = new_list_obj();
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    jc_list_add(list, v);
  }
  return list;
}

/* attach iterator/spliterator/summary/collector/parallel implementations below */

/* ---------------------------------------------------- summary statistics */

typedef struct jc_int_stats { int64_t count; int64_t sum; int64_t min; int64_t max; } jc_int_stats;
typedef struct jc_long_stats { int64_t count; int64_t sum; int64_t min; int64_t max; } jc_long_stats;
typedef struct jc_double_stats { int64_t count; double sum; double min; double max; } jc_double_stats;

static jc_int_stats *intstats_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_int_stats *p = *(jc_int_stats **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}
static jc_long_stats *longstats_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_long_stats *p = *(jc_long_stats **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}
static jc_double_stats *doublestats_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_double_stats *p = *(jc_double_stats **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

void jc_intstats_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_int_stats *s = (jc_int_stats *)GC_MALLOC(sizeof *s);
  s->count = 0; s->sum = 0; s->min = INT32_MAX; s->max = INT32_MIN;
  *(jc_int_stats **)((char *)(intptr_t)o + 8) = s;
}
void jc_longstats_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_long_stats *s = (jc_long_stats *)GC_MALLOC(sizeof *s);
  s->count = 0; s->sum = 0; s->min = INT64_MAX; s->max = INT64_MIN;
  *(jc_long_stats **)((char *)(intptr_t)o + 8) = s;
}
void jc_doublestats_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_double_stats *s = (jc_double_stats *)GC_MALLOC(sizeof *s);
  s->count = 0; s->sum = 0.0; s->min = HUGE_VAL; s->max = -HUGE_VAL;
  *(jc_double_stats **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_intstats_new(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/IntSummaryStatistics"));
  jc_intstats_init(o);
  return o;
}
int64_t jc_longstats_new(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LongSummaryStatistics"));
  jc_longstats_init(o);
  return o;
}
int64_t jc_doublestats_new(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/DoubleSummaryStatistics"));
  jc_doublestats_init(o);
  return o;
}

void jc_intstats_accept(int64_t o, int32_t v) {
  jc_int_stats *s = intstats_of(o);
  s->count++; s->sum += v;
  if (v < s->min) s->min = v;
  if (v > s->max) s->max = v;
}
void jc_intstats_combine(int64_t o, int64_t other) {
  jc_int_stats *a = intstats_of(o), *b = intstats_of(other);
  if (b->count == 0) return;
  a->count += b->count; a->sum += b->sum;
  if (b->min < a->min) a->min = b->min;
  if (b->max > a->max) a->max = b->max;
}
void jc_longstats_accept(int64_t o, int64_t v) {
  jc_long_stats *s = longstats_of(o);
  s->count++; s->sum += v;
  if (v < s->min) s->min = v;
  if (v > s->max) s->max = v;
}
void jc_longstats_accept_int(int64_t o, int32_t v) { jc_longstats_accept(o, (int64_t)v); }
void jc_intstats_init4(int64_t o, int64_t count, int32_t min, int32_t max, int64_t sum) {
  jc_intstats_init(o);
  jc_int_stats *s = intstats_of(o);
  s->count = count; s->sum = sum; s->min = min; s->max = max;
}
void jc_longstats_init4(int64_t o, int64_t count, int64_t min, int64_t max, int64_t sum) {
  jc_longstats_init(o);
  jc_long_stats *s = longstats_of(o);
  s->count = count; s->sum = sum; s->min = min; s->max = max;
}
void jc_doublestats_init4(int64_t o, int64_t count, int64_t minbits, int64_t maxbits, int64_t sumbits) {
  jc_doublestats_init(o);
  jc_double_stats *s = doublestats_of(o);
  s->count = count; s->sum = d_of_bits(sumbits);
  s->min = d_of_bits(minbits); s->max = d_of_bits(maxbits);
}
void jc_longstats_combine(int64_t o, int64_t other) {
  jc_long_stats *a = longstats_of(o), *b = longstats_of(other);
  if (b->count == 0) return;
  a->count += b->count; a->sum += b->sum;
  if (b->min < a->min) a->min = b->min;
  if (b->max > a->max) a->max = b->max;
}
void jc_doublestats_accept(int64_t o, int64_t bits) {
  jc_double_stats *s = doublestats_of(o);
  double v = d_of_bits(bits);
  s->count++; s->sum += v;
  if (v < s->min) s->min = v;
  if (v > s->max) s->max = v;
}
void jc_doublestats_combine(int64_t o, int64_t other) {
  jc_double_stats *a = doublestats_of(o), *b = doublestats_of(other);
  if (b->count == 0) return;
  a->count += b->count; a->sum += b->sum;
  if (b->min < a->min) a->min = b->min;
  if (b->max > a->max) a->max = b->max;
}

int64_t jc_intstats_count(int64_t o) { return intstats_of(o)->count; }
int64_t jc_intstats_sum(int64_t o) { return intstats_of(o)->sum; }
int32_t jc_intstats_min(int64_t o) { return (int32_t)intstats_of(o)->min; }
int32_t jc_intstats_max(int64_t o) { return (int32_t)intstats_of(o)->max; }
int64_t jc_intstats_avg(int64_t o) {
  jc_int_stats *s = intstats_of(o);
  return bits_of_d(s->count == 0 ? 0.0 : (double)s->sum / (double)s->count);
}
int64_t jc_longstats_count(int64_t o) { return longstats_of(o)->count; }
int64_t jc_longstats_sum(int64_t o) { return longstats_of(o)->sum; }
int64_t jc_longstats_min(int64_t o) { return longstats_of(o)->min; }
int64_t jc_longstats_max(int64_t o) { return longstats_of(o)->max; }
int64_t jc_longstats_avg(int64_t o) {
  jc_long_stats *s = longstats_of(o);
  return bits_of_d(s->count == 0 ? 0.0 : (double)s->sum / (double)s->count);
}
int64_t jc_doublestats_count(int64_t o) { return doublestats_of(o)->count; }
int64_t jc_doublestats_sum(int64_t o) { return bits_of_d(doublestats_of(o)->sum); }
int64_t jc_doublestats_min(int64_t o) { return bits_of_d(doublestats_of(o)->min); }
int64_t jc_doublestats_max(int64_t o) { return bits_of_d(doublestats_of(o)->max); }
int64_t jc_doublestats_avg(int64_t o) {
  jc_double_stats *s = doublestats_of(o);
  return bits_of_d(s->count == 0 ? 0.0 : s->sum / (double)s->count);
}
static void stream_sb_append_f6(int64_t sb, double v) {
  if (isnan(v)) { jc_sb_append_str(sb, jc_string_from_utf8("NaN", 3)); return; }
  if (isinf(v)) {
    if (v < 0) jc_sb_append_str(sb, jc_string_from_utf8("-Infinity", 9));
    else jc_sb_append_str(sb, jc_string_from_utf8("Infinity", 8));
    return;
  }
  char buf[128];
  int n = snprintf(buf, sizeof buf, "%.6f", v);
  if (n < 0) n = 0;
  if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
  jc_sb_append_str(sb, jc_string_from_utf8(buf, n));
}
int64_t jc_intstats_toString(int64_t o) {
  jc_int_stats *s = intstats_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("IntSummaryStatistics{count=", 27));
  jc_sb_append_long(sb, s->count);
  jc_sb_append_str(sb, jc_string_from_utf8(", sum=", 6));
  jc_sb_append_long(sb, s->sum);
  jc_sb_append_str(sb, jc_string_from_utf8(", min=", 6));
  jc_sb_append_int(sb, (int32_t)s->min);
  jc_sb_append_str(sb, jc_string_from_utf8(", average=", 10));
  double avg = s->count == 0 ? 0.0 : (double)s->sum / (double)s->count;
  stream_sb_append_f6(sb, avg);
  jc_sb_append_str(sb, jc_string_from_utf8(", max=", 6));
  jc_sb_append_int(sb, (int32_t)s->max);
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}
int64_t jc_longstats_toString(int64_t o) {
  jc_long_stats *s = longstats_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("LongSummaryStatistics{count=", 28));
  jc_sb_append_long(sb, s->count);
  jc_sb_append_str(sb, jc_string_from_utf8(", sum=", 6));
  jc_sb_append_long(sb, s->sum);
  jc_sb_append_str(sb, jc_string_from_utf8(", min=", 6));
  jc_sb_append_long(sb, s->min);
  jc_sb_append_str(sb, jc_string_from_utf8(", average=", 10));
  double avg = s->count == 0 ? 0.0 : (double)s->sum / (double)s->count;
  stream_sb_append_f6(sb, avg);
  jc_sb_append_str(sb, jc_string_from_utf8(", max=", 6));
  jc_sb_append_long(sb, s->max);
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}
int64_t jc_doublestats_toString(int64_t o) {
  jc_double_stats *s = doublestats_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("DoubleSummaryStatistics{count=", 30));
  jc_sb_append_long(sb, s->count);
  jc_sb_append_str(sb, jc_string_from_utf8(", sum=", 6));
  stream_sb_append_f6(sb, s->sum);
  jc_sb_append_str(sb, jc_string_from_utf8(", min=", 6));
  stream_sb_append_f6(sb, s->min);
  jc_sb_append_str(sb, jc_string_from_utf8(", average=", 10));
  double avg = s->count == 0 ? 0.0 : s->sum / (double)s->count;
  stream_sb_append_f6(sb, avg);
  jc_sb_append_str(sb, jc_string_from_utf8(", max=", 6));
  stream_sb_append_f6(sb, s->max);
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------------------- optionals */

static int64_t optional_int_new(int32_t v, int32_t present) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/OptionalInt"));
  *(int32_t *)((char *)o + 8) = v;
  *(int32_t *)((char *)o + 16) = present;
  return (int64_t)(intptr_t)o;
}
int64_t jc_optint_empty(void) { return optional_int_new(0, 0); }
int64_t jc_optint_of(int32_t v) { return optional_int_new(v, 1); }
int32_t jc_optint_isPresent(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + 16) != 0;
}
int32_t jc_optint_isEmpty(int64_t o) { return !jc_optint_isPresent(o); }
int32_t jc_optint_get(int64_t o) {
  if (!jc_optint_isPresent(o)) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No value present");
  return *(int32_t *)((char *)(intptr_t)o + 8);
}
int32_t jc_optint_orElse(int64_t o, int32_t def) { return jc_optint_isPresent(o) ? *(int32_t *)((char *)(intptr_t)o + 8) : def; }
int32_t jc_optint_orElseGet(int64_t o, int64_t supplier) {
  if (jc_optint_isPresent(o)) return *(int32_t *)((char *)(intptr_t)o + 8);
  if (supplier == 0) jc_throw_null();
  void *p = stream_iface(supplier, "java/util/function/IntSupplier", "getAsInt", "()I");
  return ((int32_t (*)(int64_t))p)(supplier);
}
void jc_optint_ifPresent(int64_t o, int64_t cons) {
  if (!jc_optint_isPresent(o)) return;
  if (cons == 0) jc_throw_null();
  void *p = stream_iface(cons, "java/util/function/IntConsumer", "accept", "(I)V");
  ((void (*)(int64_t, int32_t))p)(cons, *(int32_t *)((char *)(intptr_t)o + 8));
}
int32_t jc_optint_orElseThrow(int64_t o) { return jc_optint_get(o); }
int64_t jc_optint_stream(int64_t o) {
  if (!jc_optint_isPresent(o)) return jc_stream_empty(JC_SK_INT);
  return jc_stream_of_int(*(int32_t *)((char *)(intptr_t)o + 8));
}
int64_t jc_optint_toString(int64_t o) {
  if (!jc_optint_isPresent(o)) return jc_string_from_utf8("OptionalInt.empty", 17);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("OptionalInt[", 12));
  jc_sb_append_int(sb, *(int32_t *)((char *)(intptr_t)o + 8));
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
int32_t jc_optint_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int32_t pa = jc_optint_isPresent(a), pb = jc_optint_isPresent(b);
  if (pa != pb) return 0;
  return !pa || *(int32_t *)((char *)(intptr_t)a + 8) == *(int32_t *)((char *)(intptr_t)b + 8);
}
int32_t jc_optint_hashCode(int64_t o) { return jc_optint_isPresent(o) ? *(int32_t *)((char *)(intptr_t)o + 8) : 0; }

static int64_t optional_long_new(int64_t v, int32_t present) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/OptionalLong"));
  *(int64_t *)((char *)o + 8) = v;
  *(int32_t *)((char *)o + 16) = present;
  return (int64_t)(intptr_t)o;
}
int64_t jc_optlong_empty(void) { return optional_long_new(0, 0); }
int64_t jc_optlong_of(int64_t v) { return optional_long_new(v, 1); }
int32_t jc_optlong_isPresent(int64_t o) { return o != 0 && *(int32_t *)((char *)(intptr_t)o + 16) != 0; }
int32_t jc_optlong_isEmpty(int64_t o) { return !jc_optlong_isPresent(o); }
int64_t jc_optlong_get(int64_t o) {
  if (!jc_optlong_isPresent(o)) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No value present");
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_optlong_orElse(int64_t o, int64_t def) { return jc_optlong_isPresent(o) ? *(int64_t *)((char *)(intptr_t)o + 8) : def; }
int64_t jc_optlong_orElseGet(int64_t o, int64_t supplier) {
  if (jc_optlong_isPresent(o)) return *(int64_t *)((char *)(intptr_t)o + 8);
  if (supplier == 0) jc_throw_null();
  void *p = stream_iface(supplier, "java/util/function/LongSupplier", "getAsLong", "()J");
  return ((int64_t (*)(int64_t))p)(supplier);
}
void jc_optlong_ifPresent(int64_t o, int64_t cons) {
  if (!jc_optlong_isPresent(o)) return;
  if (cons == 0) jc_throw_null();
  void *p = stream_iface(cons, "java/util/function/LongConsumer", "accept", "(J)V");
  ((void (*)(int64_t, int64_t))p)(cons, *(int64_t *)((char *)(intptr_t)o + 8));
}
int64_t jc_optlong_orElseThrow(int64_t o) { return jc_optlong_get(o); }
int64_t jc_optlong_stream(int64_t o) {
  if (!jc_optlong_isPresent(o)) return jc_stream_empty(JC_SK_LONG);
  return jc_stream_of_long(*(int64_t *)((char *)(intptr_t)o + 8));
}
int64_t jc_optlong_toString(int64_t o) {
  if (!jc_optlong_isPresent(o)) return jc_string_from_utf8("OptionalLong.empty", 18);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("OptionalLong[", 13));
  jc_sb_append_long(sb, *(int64_t *)((char *)(intptr_t)o + 8));
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
int32_t jc_optlong_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int32_t pa = jc_optlong_isPresent(a), pb = jc_optlong_isPresent(b);
  if (pa != pb) return 0;
  return !pa || *(int64_t *)((char *)(intptr_t)a + 8) == *(int64_t *)((char *)(intptr_t)b + 8);
}
int32_t jc_optlong_hashCode(int64_t o) {
  if (!jc_optlong_isPresent(o)) return 0;
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 8);
  return (int32_t)(v ^ ((uint64_t)v >> 32));
}

static int64_t optional_double_new(int64_t bits, int32_t present) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/OptionalDouble"));
  *(int64_t *)((char *)o + 8) = bits;
  *(int32_t *)((char *)o + 16) = present;
  return (int64_t)(intptr_t)o;
}
int64_t jc_optdouble_empty(void) { return optional_double_new(0, 0); }
int64_t jc_optdouble_of(int64_t bits) { return optional_double_new(bits, 1); }
int32_t jc_optdouble_isPresent(int64_t o) { return o != 0 && *(int32_t *)((char *)(intptr_t)o + 16) != 0; }
int32_t jc_optdouble_isEmpty(int64_t o) { return !jc_optdouble_isPresent(o); }
int64_t jc_optdouble_get(int64_t o) {
  if (!jc_optdouble_isPresent(o)) jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No value present");
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_optdouble_orElse(int64_t o, int64_t bits) { return jc_optdouble_isPresent(o) ? *(int64_t *)((char *)(intptr_t)o + 8) : bits; }
int64_t jc_optdouble_orElseGet(int64_t o, int64_t supplier) {
  if (jc_optdouble_isPresent(o)) return *(int64_t *)((char *)(intptr_t)o + 8);
  if (supplier == 0) jc_throw_null();
  void *p = stream_iface(supplier, "java/util/function/DoubleSupplier", "getAsDouble", "()D");
  return ((int64_t (*)(int64_t))p)(supplier);
}
void jc_optdouble_ifPresent(int64_t o, int64_t cons) {
  if (!jc_optdouble_isPresent(o)) return;
  if (cons == 0) jc_throw_null();
  void *p = stream_iface(cons, "java/util/function/DoubleConsumer", "accept", "(D)V");
  ((void (*)(int64_t, int64_t))p)(cons, *(int64_t *)((char *)(intptr_t)o + 8));
}
int64_t jc_optdouble_orElseThrow(int64_t o) { return jc_optdouble_get(o); }
int64_t jc_optdouble_stream(int64_t o) {
  if (!jc_optdouble_isPresent(o)) return jc_stream_empty(JC_SK_DOUBLE);
  return jc_stream_of_double(*(int64_t *)((char *)(intptr_t)o + 8));
}
int64_t jc_optdouble_toString(int64_t o) {
  if (!jc_optdouble_isPresent(o)) return jc_string_from_utf8("OptionalDouble.empty", 20);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("OptionalDouble[", 15));
  jc_sb_append_double(sb, *(int64_t *)((char *)(intptr_t)o + 8));
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
int32_t jc_optdouble_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int32_t pa = jc_optdouble_isPresent(a), pb = jc_optdouble_isPresent(b);
  if (pa != pb) return 0;
  if (!pa) return 1;
  return stream_canon_double(*(int64_t *)((char *)(intptr_t)a + 8)) ==
         stream_canon_double(*(int64_t *)((char *)(intptr_t)b + 8));
}
int32_t jc_optdouble_hashCode(int64_t o) {
  if (!jc_optdouble_isPresent(o)) return 0;
  int64_t bits = stream_canon_double(*(int64_t *)((char *)(intptr_t)o + 8));
  return (int32_t)(bits ^ ((uint64_t)bits >> 32));
}

/* ------------------------------------------------------------- collectors */

#define JC_COLL_TO_LIST 0
#define JC_COLL_TO_SET 1
#define JC_COLL_JOINING 2
#define JC_COLL_COUNTING 3
#define JC_COLL_TO_COLLECTION 4
#define JC_COLL_MAPPING 5
#define JC_COLL_FILTERING 6
#define JC_COLL_FLAT_MAPPING 7
#define JC_COLL_AND_THEN 8
#define JC_COLL_REDUCING 9
#define JC_COLL_REDUCING_OPT 10
#define JC_COLL_SUMMING_I 11
#define JC_COLL_SUMMING_L 12
#define JC_COLL_SUMMING_D 13
#define JC_COLL_AVERAGING_I 14
#define JC_COLL_AVERAGING_L 15
#define JC_COLL_AVERAGING_D 16
#define JC_COLL_SUMMARIZING_I 17
#define JC_COLL_SUMMARIZING_L 18
#define JC_COLL_SUMMARIZING_D 19
#define JC_COLL_MIN_BY 20
#define JC_COLL_MAX_BY 21
#define JC_COLL_TO_MAP 22
#define JC_COLL_GROUPING 23
#define JC_COLL_PARTITIONING 24
#define JC_COLL_TEEING 25
#define JC_COLL_CUSTOM 26
#define JC_COLL_TO_UNMOD_LIST 27
#define JC_COLL_TO_UNMOD_SET 28
#define JC_COLL_TO_UNMOD_MAP 29

typedef struct jc_collector {
  int32_t kind;
  int32_t flags;
  int64_t a;
  int64_t b;
  int64_t c;
  int64_t d;
  int64_t e;
} jc_collector;

static int64_t collector_of(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t c = *(int64_t *)((char *)(intptr_t)o + 8);
  if (c == 0) jc_throw_null();
  return c;
}

static int64_t collector_wrap(int32_t kind, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/stream/Collector"));
  jc_collector *col = (jc_collector *)GC_MALLOC(sizeof(jc_collector));
  col->kind = kind; col->flags = 0; col->a = a; col->b = b; col->c = c; col->d = d; col->e = e;
  *(jc_collector **)((char *)o + 8) = col;
  return (int64_t)(intptr_t)o;
}

int64_t jc_collector_new(int32_t kind, int64_t sep, int64_t prefix, int64_t suffix) {
  if (kind == JC_COLL_JOINING) return collector_wrap(JC_COLL_JOINING, sep, prefix, suffix, 0, 0);
  return collector_wrap(kind, 0, 0, 0, 0, 0);
}
int64_t jc_collector_toList(void) { return collector_wrap(JC_COLL_TO_LIST, 0, 0, 0, 0, 0); }
int64_t jc_collector_toSet(void) { return collector_wrap(JC_COLL_TO_SET, 0, 0, 0, 0, 0); }
int64_t jc_collector_toUnmodList(void) { return collector_wrap(JC_COLL_TO_UNMOD_LIST, 0, 0, 0, 0, 0); }
int64_t jc_collector_toUnmodSet(void) { return collector_wrap(JC_COLL_TO_UNMOD_SET, 0, 0, 0, 0, 0); }
int64_t jc_collector_joining(void) {
  return collector_wrap(JC_COLL_JOINING, jc_string_from_utf8("", 0), jc_string_from_utf8("", 0), jc_string_from_utf8("", 0), 0, 0);
}
int64_t jc_collector_joining_sep(int64_t sep) {
  return collector_wrap(JC_COLL_JOINING, sep, jc_string_from_utf8("", 0), jc_string_from_utf8("", 0), 0, 0);
}
int64_t jc_collector_joining3(int64_t sep, int64_t prefix, int64_t suffix) {
  return collector_wrap(JC_COLL_JOINING, sep, prefix, suffix, 0, 0);
}
int64_t jc_collector_counting(void) { return collector_wrap(JC_COLL_COUNTING, 0, 0, 0, 0, 0); }
int64_t jc_collector_toCollection(int64_t supplier) {
  if (supplier == 0) jc_throw_null();
  return collector_wrap(JC_COLL_TO_COLLECTION, supplier, 0, 0, 0, 0);
}
int64_t jc_collector_mapping(int64_t fn, int64_t downstream) {
  if (fn == 0) jc_throw_null();
  return collector_wrap(JC_COLL_MAPPING, (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(downstream), fn, 0, 0, 0);
}
int64_t jc_collector_filtering(int64_t pred, int64_t downstream) {
  if (pred == 0) jc_throw_null();
  return collector_wrap(JC_COLL_FILTERING, (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(downstream), pred, 0, 0, 0);
}
int64_t jc_collector_flatMapping(int64_t fn, int64_t downstream) {
  if (fn == 0) jc_throw_null();
  return collector_wrap(JC_COLL_FLAT_MAPPING, (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(downstream), fn, 0, 0, 0);
}
int64_t jc_collector_andThen(int64_t downstream, int64_t fn) {
  if (fn == 0) jc_throw_null();
  return collector_wrap(JC_COLL_AND_THEN, (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(downstream), fn, 0, 0, 0);
}
int64_t jc_collector_reducing_id(int64_t identity, int64_t op) {
  if (op == 0) jc_throw_null();
  return collector_wrap(JC_COLL_REDUCING, identity, 0, op, 0, 0);
}
int64_t jc_collector_reducing_map(int64_t identity, int64_t mapper, int64_t op) {
  if (mapper == 0 || op == 0) jc_throw_null();
  return collector_wrap(JC_COLL_REDUCING, identity, mapper, op, 0, 0);
}
int64_t jc_collector_reducing_opt(int64_t op) {
  if (op == 0) jc_throw_null();
  return collector_wrap(JC_COLL_REDUCING_OPT, op, 0, 0, 0, 0);
}
int64_t jc_collector_summing(int64_t mapper, int32_t kind) {
  if (mapper == 0) jc_throw_null();
  int32_t k = kind == JC_SK_INT ? JC_COLL_SUMMING_I : (kind == JC_SK_LONG ? JC_COLL_SUMMING_L : JC_COLL_SUMMING_D);
  return collector_wrap(k, mapper, 0, 0, 0, 0);
}
int64_t jc_collector_averaging(int64_t mapper, int32_t kind) {
  if (mapper == 0) jc_throw_null();
  int32_t k = kind == JC_SK_INT ? JC_COLL_AVERAGING_I : (kind == JC_SK_LONG ? JC_COLL_AVERAGING_L : JC_COLL_AVERAGING_D);
  return collector_wrap(k, mapper, 0, 0, 0, 0);
}
int64_t jc_collector_summarizing(int64_t mapper, int32_t kind) {
  if (mapper == 0) jc_throw_null();
  int32_t k = kind == JC_SK_INT ? JC_COLL_SUMMARIZING_I : (kind == JC_SK_LONG ? JC_COLL_SUMMARIZING_L : JC_COLL_SUMMARIZING_D);
  return collector_wrap(k, mapper, 0, 0, 0, 0);
}
int64_t jc_collector_minmax(int64_t cmp, int32_t is_max) {
  if (cmp == 0) jc_throw_null();
  return collector_wrap(is_max ? JC_COLL_MAX_BY : JC_COLL_MIN_BY, cmp, 0, 0, 0, 0);
}
int64_t jc_collector_toMap(int64_t key_fn, int64_t val_fn, int64_t merge_fn, int64_t map_supplier, int32_t unmod) {
  if (key_fn == 0 || val_fn == 0) jc_throw_null();
  int64_t obj = collector_wrap(unmod == 1 ? JC_COLL_TO_UNMOD_MAP : JC_COLL_TO_MAP, key_fn, val_fn, merge_fn, map_supplier, 0);
  ((jc_collector *)(intptr_t)collector_of(obj))->flags = unmod;
  return obj;
}
static int64_t jc_collector_grouping_impl(int64_t classifier, int64_t downstream, int64_t map_supplier);
int64_t jc_collector_grouping3(int64_t classifier, int64_t map_supplier, int64_t downstream) {
  return jc_collector_grouping_impl(classifier, downstream, map_supplier);
}
int64_t jc_collector_grouping(int64_t classifier, int64_t downstream, int64_t map_supplier) {
  return jc_collector_grouping_impl(classifier, downstream, map_supplier);
}
static int64_t jc_collector_grouping_impl(int64_t classifier, int64_t downstream, int64_t map_supplier) {
  if (classifier == 0) jc_throw_null();
  int64_t down = downstream == 0 ? 0 : (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(downstream);
  return collector_wrap(JC_COLL_GROUPING, classifier, down, map_supplier, 0, 0);
}
int64_t jc_collector_partitioning(int64_t pred, int64_t downstream) {
  if (pred == 0) jc_throw_null();
  int64_t down = downstream == 0 ? 0 : (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(downstream);
  return collector_wrap(JC_COLL_PARTITIONING, pred, down, 0, 0, 0);
}
static int64_t g_collector_chars[3];
int64_t jc_collector_supplier(int64_t o) {
  jc_collector *c = (jc_collector *)(intptr_t)collector_of(o);
  return c->kind == JC_COLL_CUSTOM ? c->a : 0;
}
int64_t jc_collector_accumulator(int64_t o) {
  jc_collector *c = (jc_collector *)(intptr_t)collector_of(o);
  return c->kind == JC_COLL_CUSTOM ? c->b : 0;
}
int64_t jc_collector_combiner(int64_t o) {
  jc_collector *c = (jc_collector *)(intptr_t)collector_of(o);
  return c->kind == JC_COLL_CUSTOM ? c->c : 0;
}
int64_t jc_collector_finisher(int64_t o) {
  jc_collector *c = (jc_collector *)(intptr_t)collector_of(o);
  if (c->kind == JC_COLL_CUSTOM && c->d != 0) return c->d;
  return jc_function_identity();
}
int64_t jc_collector_characteristics(int64_t o) {
  (void)o;
  int64_t m = stream_new_map_obj();
  return jc_map_keySet(m);
}
int64_t jc_collector_characteristic(int32_t id) {
  if (id < 0 || id > 2) id = 0;
  if (g_collector_chars[id] == 0) {
    int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/stream/Collector$Characteristics"));
    const char *names[3] = {"CONCURRENT", "UNORDERED", "IDENTITY_FINISH"};
    jc_enum_init(o, jc_string_from_utf8(names[id], (int32_t)strlen(names[id])), id);
    g_collector_chars[id] = o;
  }
  return g_collector_chars[id];
}
int64_t jc_collector_teeing(int64_t d1, int64_t d2, int64_t merger) {
  if (merger == 0) jc_throw_null();
  return collector_wrap(JC_COLL_TEEING,
    (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(d1),
    (int64_t)(intptr_t)(jc_collector *)(intptr_t)collector_of(d2), merger, 0, 0);
}
int64_t jc_collector_of4(int64_t supplier, int64_t acc, int64_t comb, int64_t chars) {
  (void)chars;
  if (supplier == 0 || acc == 0 || comb == 0) jc_throw_null();
  return collector_wrap(JC_COLL_CUSTOM, supplier, acc, comb, 0, 0);
}
int64_t jc_collector_of5(int64_t supplier, int64_t acc, int64_t comb, int64_t fin, int64_t chars) {
  (void)chars;
  if (supplier == 0 || acc == 0 || comb == 0 || fin == 0) jc_throw_null();
  return collector_wrap(JC_COLL_CUSTOM, supplier, acc, comb, fin, 0);
}

typedef struct jc_collect_state {
  jc_collector *c;
  int64_t val;
  int64_t val2;
  int64_t val3;
  int64_t count;
  int64_t isum;
  int64_t lsum;
  double dsum;
  double dsum_comp;
  int32_t has;
  int32_t _pad;
  int64_t best;
  int64_t stats;
  struct jc_collect_state *left;
  struct jc_collect_state *right;
} jc_collect_state;

static jc_collector *collector_default_list(void) {
  static jc_collector *def;
  if (def == NULL) { def = (jc_collector *)GC_MALLOC(sizeof(jc_collector)); memset(def, 0, sizeof *def); def->kind = JC_COLL_TO_LIST; }
  return def;
}

static jc_collect_state *collect_state_new(jc_collector *c);

static int64_t stream_map_to_int(int64_t fn, int64_t elem) {
  if (fn == 0) jc_throw_null();
  void *p = stream_iface(fn, "java/util/function/ToIntFunction", "applyAsInt", "(Ljava/lang/Object;)I");
  return ((int32_t (*)(int64_t, int64_t))p)(fn, elem);
}
static int64_t stream_map_to_long(int64_t fn, int64_t elem) {
  if (fn == 0) jc_throw_null();
  void *p = stream_iface(fn, "java/util/function/ToLongFunction", "applyAsLong", "(Ljava/lang/Object;)J");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, elem);
}
static int64_t stream_map_to_double_bits(int64_t fn, int64_t elem) {
  if (fn == 0) jc_throw_null();
  void *p = stream_iface(fn, "java/util/function/ToDoubleFunction", "applyAsDouble", "(Ljava/lang/Object;)D");
  return ((int64_t (*)(int64_t, int64_t))p)(fn, elem);
}
static int32_t stream_cmp_call(int64_t cmp, int64_t a, int64_t b) {
  if (cmp == 0) jc_throw_null();
  void *p = stream_iface(cmp, "java/util/Comparator", "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  return ((int32_t (*)(int64_t, int64_t, int64_t))p)(cmp, a, b);
}
static int64_t stream_binary_apply(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *p = stream_iface(fn, "java/util/function/BinaryOperator", "apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t, int64_t))p)(fn, a, b);
}
static int64_t stream_merge_apply(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *p = stream_iface(fn, "java/util/function/BiFunction", "apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t, int64_t))p)(fn, a, b);
}
static void stream_biaccept(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *p = stream_iface(fn, "java/util/function/BiConsumer", "accept", "(Ljava/lang/Object;Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t, int64_t))p)(fn, a, b);
}

static jc_collect_state *collect_state_new(jc_collector *c) {
  if (c == NULL) jc_throw_null();
  jc_collect_state *s = (jc_collect_state *)GC_MALLOC(sizeof(jc_collect_state));
  memset(s, 0, sizeof *s);
  s->c = c;
  switch (c->kind) {
    case JC_COLL_TO_LIST:
    case JC_COLL_TO_UNMOD_LIST:
    case JC_COLL_JOINING:
      s->val = new_list_obj();
      if (c->kind == JC_COLL_JOINING) s->val = jc_sb_new();
      break;
    case JC_COLL_TO_SET:
    case JC_COLL_TO_UNMOD_SET:
      s->val = stream_new_map_obj();
      break;
    case JC_COLL_TO_COLLECTION:
      s->val = stream_call_supplier(JC_SK_OBJ, c->a);
      if (s->val == 0) jc_throw_null();
      break;
    case JC_COLL_MAPPING:
    case JC_COLL_FILTERING:
    case JC_COLL_FLAT_MAPPING:
    case JC_COLL_AND_THEN:
      s->left = collect_state_new((jc_collector *)(intptr_t)c->a);
      break;
    case JC_COLL_TEEING:
      s->left = collect_state_new((jc_collector *)(intptr_t)c->a);
      s->right = collect_state_new((jc_collector *)(intptr_t)c->b);
      break;
    case JC_COLL_SUMMARIZING_I:
      s->stats = jc_intstats_new();
      break;
    case JC_COLL_SUMMARIZING_L:
      s->stats = jc_longstats_new();
      break;
    case JC_COLL_SUMMARIZING_D:
      s->stats = jc_doublestats_new();
      break;
    case JC_COLL_TO_MAP:
    case JC_COLL_TO_UNMOD_MAP:
      if (c->d != 0) {
        s->val = stream_call_supplier(JC_SK_OBJ, c->d);
        if (s->val == 0) jc_throw_null();
      } else if (c->flags == 2) {
        s->val = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/concurrent/ConcurrentHashMap"));
        jc_map_init(s->val);
      } else {
        s->val = stream_new_map_obj();
      }
      break;
    case JC_COLL_GROUPING: {
      if (c->c != 0) {
        s->val = stream_call_supplier(JC_SK_OBJ, c->c);
        if (s->val == 0) jc_throw_null();
      } else {
        s->val = stream_new_map_obj();
      }
      break;
    }
    case JC_COLL_PARTITIONING: {
      s->val = stream_new_map_obj();
      jc_collector *down = c->b == 0 ? collector_default_list() : (jc_collector *)(intptr_t)c->b;
      jc_map_put(s->val, jc_box_false(), (int64_t)(intptr_t)collect_state_new(down));
      jc_map_put(s->val, jc_box_true(), (int64_t)(intptr_t)collect_state_new(down));
      break;
    }
    case JC_COLL_CUSTOM:
      s->val = stream_call_supplier(JC_SK_OBJ, c->a);
      if (s->val == 0) jc_throw_null();
      break;
    default:
      break;
  }
  return s;
}

static void stream_drain_and_feed_stream(int64_t stream_obj, jc_collect_state *down);

static void collector_feed(jc_collect_state *s, int64_t elem) {
  jc_collector *c = s->c;
  switch (c->kind) {
    case JC_COLL_TO_LIST:
    case JC_COLL_TO_UNMOD_LIST:
      jc_list_add(s->val, elem);
      s->count++;
      break;
    case JC_COLL_TO_SET:
    case JC_COLL_TO_UNMOD_SET:
      jc_map_put(s->val, elem, jc_box_true());
      s->count++;
      break;
    case JC_COLL_TO_COLLECTION:
      jc_coll_add(s->val, elem);
      s->count++;
      break;
    case JC_COLL_JOINING:
      if (s->count > 0) jc_sb_append_str(s->val, c->a);
      jc_sb_append_obj(s->val, elem);
      s->count++;
      break;
    case JC_COLL_COUNTING:
      s->count++;
      break;
    case JC_COLL_MAPPING: {
      int64_t mapped = stream_call_obj(c->b, elem);
      collector_feed(s->left, mapped);
      break;
    }
    case JC_COLL_FILTERING:
      if (stream_call_pred(JC_SK_OBJ, c->b, elem)) collector_feed(s->left, elem);
      break;
    case JC_COLL_FLAT_MAPPING: {
      int64_t sub = stream_call_obj(c->b, elem);
      if (sub == 0) break;
      stream_drain_and_feed_stream(sub, s->left);
      break;
    }
    case JC_COLL_AND_THEN:
      collector_feed(s->left, elem);
      break;
    case JC_COLL_REDUCING: {
      int64_t v = c->b != 0 ? stream_call_obj(c->b, elem) : elem;
      if (!s->has) { s->val = c->a; s->has = 1; }
      s->val = stream_binary_apply(c->c, s->val, v);
      break;
    }
    case JC_COLL_REDUCING_OPT: {
      if (!s->has) { s->val = elem; s->has = 1; }
      else s->val = stream_binary_apply(c->a, s->val, elem);
      break;
    }
    case JC_COLL_SUMMING_I:
      s->isum = (int64_t)(int32_t)((int32_t)s->isum + (int32_t)stream_map_to_int(c->a, elem));
      break;
    case JC_COLL_SUMMING_L:
      s->lsum += stream_map_to_long(c->a, elem);
      break;
    case JC_COLL_SUMMING_D:
      s->dsum += d_of_bits(stream_map_to_double_bits(c->a, elem));
      break;
    case JC_COLL_AVERAGING_I:
      s->lsum += stream_map_to_int(c->a, elem);
      s->count++;
      break;
    case JC_COLL_AVERAGING_L:
      s->lsum += stream_map_to_long(c->a, elem);
      s->count++;
      break;
    case JC_COLL_AVERAGING_D:
      s->dsum += d_of_bits(stream_map_to_double_bits(c->a, elem));
      s->count++;
      break;
    case JC_COLL_SUMMARIZING_I:
      jc_intstats_accept(s->stats, (int32_t)stream_map_to_int(c->a, elem));
      break;
    case JC_COLL_SUMMARIZING_L:
      jc_longstats_accept(s->stats, stream_map_to_long(c->a, elem));
      break;
    case JC_COLL_SUMMARIZING_D:
      jc_doublestats_accept(s->stats, stream_map_to_double_bits(c->a, elem));
      break;
    case JC_COLL_MIN_BY:
    case JC_COLL_MAX_BY: {
      if (!s->has) { s->best = elem; s->has = 1; break; }
      int32_t r = stream_cmp_call(c->a, elem, s->best);
      if ((c->kind == JC_COLL_MIN_BY && r < 0) || (c->kind == JC_COLL_MAX_BY && r > 0)) s->best = elem;
      break;
    }
    case JC_COLL_TO_MAP:
    case JC_COLL_TO_UNMOD_MAP: {
      int64_t key = stream_call_obj(c->a, elem);
      int64_t val = stream_call_obj(c->b, elem);
      if (val == 0) jc_throw_null();
      if (key == 0 && (c->kind == JC_COLL_TO_UNMOD_MAP || c->flags == 2)) jc_throw_null();
      if (jc_map_contains(s->val, key)) {
        if (c->c == 0) jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "Duplicate key");
        int64_t old = jc_map_get(s->val, key);
        val = stream_binary_apply(c->c, old, val);
        if (val == 0) {
          jc_map_remove(s->val, key);
          s->count++;
          break;
        }
      }
      jc_map_put(s->val, key, val);
      s->count++;
      break;
    }
    case JC_COLL_GROUPING: {
      int64_t key = stream_call_obj(c->a, elem);
      if (key == 0) jc_throw_null();
      jc_collector *down = c->b == 0 ? collector_default_list() : (jc_collector *)(intptr_t)c->b;
      jc_collect_state *child;
      if (jc_map_contains(s->val, key)) {
        child = (jc_collect_state *)(intptr_t)jc_map_get(s->val, key);
      } else {
        child = collect_state_new(down);
        jc_map_put(s->val, key, (int64_t)(intptr_t)child);
      }
      collector_feed(child, elem);
      break;
    }
    case JC_COLL_PARTITIONING: {
      int32_t test = stream_call_pred(JC_SK_OBJ, c->a, elem);
      int64_t key = test ? jc_box_true() : jc_box_false();
      jc_collect_state *child = (jc_collect_state *)(intptr_t)jc_map_get(s->val, key);
      collector_feed(child, elem);
      break;
    }
    case JC_COLL_TEEING:
      collector_feed(s->left, elem);
      collector_feed(s->right, elem);
      break;
    case JC_COLL_CUSTOM:
      stream_biaccept(c->b, s->val, elem);
      break;
    default:
      break;
  }
}

static void collect_state_combine_into(jc_collect_state *a, jc_collect_state *b) {
  jc_collector *c = a->c;
  switch (c->kind) {
    case JC_COLL_TO_LIST:
    case JC_COLL_TO_UNMOD_LIST: {
      jc_list *bl = (jc_list *)(intptr_t)b->val;
      for (int32_t i = 0; i < bl->size; i++) jc_list_add(a->val, bl->elems[i]);
      a->count += b->count;
      break;
    }
    case JC_COLL_TO_SET:
    case JC_COLL_TO_UNMOD_SET: {
      jc_map *bm = (jc_map *)(intptr_t)b->val;
      for (int32_t i = 0; i < bm->size; i++) jc_map_put(a->val, bm->keys[i], jc_box_true());
      a->count += b->count;
      break;
    }
    case JC_COLL_TO_COLLECTION: {
      jc_list *bl = (jc_list *)(intptr_t)coll_to_list(b->val);
      for (int32_t i = 0; i < bl->size; i++) jc_coll_add(a->val, bl->elems[i]);
      a->count += b->count;
      break;
    }
    case JC_COLL_JOINING: {
      if (b->count > 0) {
        if (a->count > 0) jc_sb_append_str(a->val, c->a);
        jc_sb_append_str(a->val, jc_sb_to_string(b->val));
        a->count += b->count;
      }
      break;
    }
    case JC_COLL_COUNTING:
      a->count += b->count;
      break;
    case JC_COLL_MAPPING:
    case JC_COLL_FILTERING:
    case JC_COLL_FLAT_MAPPING:
    case JC_COLL_AND_THEN:
      collect_state_combine_into(a->left, b->left);
      break;
    case JC_COLL_REDUCING:
      if (!b->has) break;
      if (!a->has) { a->val = b->val; a->has = 1; }
      else a->val = stream_binary_apply(c->c, a->val, b->val);
      break;
    case JC_COLL_REDUCING_OPT:
      if (!b->has) break;
      if (!a->has) { a->val = b->val; a->has = 1; }
      else a->val = stream_binary_apply(c->a, a->val, b->val);
      break;
    case JC_COLL_SUMMING_I:
      a->isum = (int64_t)(int32_t)((int32_t)a->isum + (int32_t)b->isum);
      break;
    case JC_COLL_SUMMING_L:
      a->lsum += b->lsum;
      break;
    case JC_COLL_SUMMING_D:
      a->dsum += b->dsum;
      break;
    case JC_COLL_AVERAGING_I:
    case JC_COLL_AVERAGING_L:
      a->lsum += b->lsum; a->count += b->count;
      break;
    case JC_COLL_AVERAGING_D:
      a->dsum += b->dsum; a->count += b->count;
      break;
    case JC_COLL_SUMMARIZING_I: jc_intstats_combine(a->stats, b->stats); break;
    case JC_COLL_SUMMARIZING_L: jc_longstats_combine(a->stats, b->stats); break;
    case JC_COLL_SUMMARIZING_D: jc_doublestats_combine(a->stats, b->stats); break;
    case JC_COLL_MIN_BY:
    case JC_COLL_MAX_BY:
      if (!b->has) break;
      if (!a->has) { a->best = b->best; a->has = 1; break; }
      if ((c->kind == JC_COLL_MIN_BY && stream_cmp_call(c->a, b->best, a->best) < 0) ||
          (c->kind == JC_COLL_MAX_BY && stream_cmp_call(c->a, b->best, a->best) > 0)) a->best = b->best;
      break;
    case JC_COLL_TO_MAP:
    case JC_COLL_TO_UNMOD_MAP: {
      jc_map *bm = (jc_map *)(intptr_t)b->val;
      for (int32_t i = 0; i < bm->size; i++) {
        int64_t k = bm->keys[i], v = bm->vals[i];
        if (v == 0) jc_throw_null();
        if (k == 0 && (c->kind == JC_COLL_TO_UNMOD_MAP || c->flags == 2)) jc_throw_null();
        if (jc_map_contains(a->val, k)) {
          if (c->c == 0) jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "Duplicate key");
          v = stream_binary_apply(c->c, jc_map_get(a->val, k), v);
          if (v == 0) {
            jc_map_remove(a->val, k);
            continue;
          }
        }
        jc_map_put(a->val, k, v);
      }
      a->count += b->count;
      break;
    }
    case JC_COLL_GROUPING: {
      jc_map *bm = (jc_map *)(intptr_t)b->val;
      for (int32_t i = 0; i < bm->size; i++) {
        int64_t k = bm->keys[i];
        jc_collect_state *bs = (jc_collect_state *)(intptr_t)bm->vals[i];
        if (jc_map_contains(a->val, k)) {
          collect_state_combine_into((jc_collect_state *)(intptr_t)jc_map_get(a->val, k), bs);
        } else {
          jc_map_put(a->val, k, (int64_t)(intptr_t)bs);
        }
      }
      break;
    }
    case JC_COLL_PARTITIONING: {
      jc_collect_state *al = (jc_collect_state *)(intptr_t)jc_map_get(a->val, jc_box_true());
      jc_collect_state *bl = (jc_collect_state *)(intptr_t)jc_map_get(b->val, jc_box_true());
      jc_collect_state *af = (jc_collect_state *)(intptr_t)jc_map_get(a->val, jc_box_false());
      jc_collect_state *bf = (jc_collect_state *)(intptr_t)jc_map_get(b->val, jc_box_false());
      collect_state_combine_into(al, bl);
      collect_state_combine_into(af, bf);
      break;
    }
    case JC_COLL_TEEING:
      collect_state_combine_into(a->left, b->left);
      collect_state_combine_into(a->right, b->right);
      break;
    case JC_COLL_CUSTOM:
      a->val = stream_binary_apply(c->c, a->val, b->val);
      break;
    default:
      break;
  }
}

static int64_t collector_finish(jc_collect_state *s) {
  jc_collector *c = s->c;
  switch (c->kind) {
    case JC_COLL_TO_LIST: return s->val;
    case JC_COLL_TO_UNMOD_LIST: return jc_collections_unmodifiable_list(s->val);
    case JC_COLL_TO_SET: {
      int64_t set = jc_map_keySet(s->val);
      return set;
    }
    case JC_COLL_TO_UNMOD_SET: return jc_collections_unmodifiable_set(jc_map_keySet(s->val));
    case JC_COLL_TO_COLLECTION: return s->val;
    case JC_COLL_JOINING: {
      int64_t sb = jc_sb_new();
      jc_sb_append_str(sb, c->b);
      jc_sb_append_str(sb, jc_sb_to_string(s->val));
      jc_sb_append_str(sb, c->c);
      return jc_sb_to_string(sb);
    }
    case JC_COLL_COUNTING: return jc_box(g_long, s->count);
    case JC_COLL_MAPPING:
    case JC_COLL_FILTERING:
    case JC_COLL_FLAT_MAPPING:
      return collector_finish(s->left);
    case JC_COLL_AND_THEN:
      return stream_call_obj(c->b, collector_finish(s->left));
    case JC_COLL_REDUCING:
      return s->has ? s->val : c->a;
    case JC_COLL_REDUCING_OPT:
      return s->has ? jc_optional_of(s->val) : jc_optional_empty();
    case JC_COLL_SUMMING_I: return jc_box(g_integer, (int64_t)(int32_t)s->isum);
    case JC_COLL_SUMMING_L: return jc_box(g_long, s->lsum);
    case JC_COLL_SUMMING_D: return jc_box(g_doublebox, bits_of_d(s->dsum));
    case JC_COLL_AVERAGING_I:
    case JC_COLL_AVERAGING_L:
      return jc_box(g_doublebox, bits_of_d(s->count == 0 ? 0.0 : (double)s->lsum / (double)s->count));
    case JC_COLL_AVERAGING_D:
      return jc_box(g_doublebox, bits_of_d(s->count == 0 ? 0.0 : s->dsum / (double)s->count));
    case JC_COLL_SUMMARIZING_I:
    case JC_COLL_SUMMARIZING_L:
    case JC_COLL_SUMMARIZING_D:
      return s->stats;
    case JC_COLL_MIN_BY:
    case JC_COLL_MAX_BY:
      return s->has ? jc_optional_of(s->best) : jc_optional_empty();
    case JC_COLL_TO_MAP:
      return s->val;
    case JC_COLL_TO_UNMOD_MAP:
      return jc_collections_unmodifiable_map(s->val);
    case JC_COLL_GROUPING: {
      int64_t out;
      if (c->c != 0) out = stream_call_supplier(JC_SK_OBJ, c->c);
      else out = stream_new_map_obj();
      if (out == 0) jc_throw_null();
      jc_map *m = (jc_map *)(intptr_t)s->val;
      for (int32_t i = 0; i < m->size; i++) {
        jc_collect_state *child = (jc_collect_state *)(intptr_t)m->vals[i];
        jc_map_put(out, m->keys[i], collector_finish(child));
      }
      return out;
    }
    case JC_COLL_PARTITIONING: {
      int64_t out = stream_new_map_obj();
      jc_collect_state *tr = (jc_collect_state *)(intptr_t)jc_map_get(s->val, jc_box_true());
      jc_collect_state *fa = (jc_collect_state *)(intptr_t)jc_map_get(s->val, jc_box_false());
      jc_map_put(out, jc_box_false(), collector_finish(fa));
      jc_map_put(out, jc_box_true(), collector_finish(tr));
      return out;
    }
    case JC_COLL_TEEING: {
      int64_t l = collector_finish(s->left);
      int64_t r = collector_finish(s->right);
      return stream_merge_apply(c->c, l, r);
    }
    case JC_COLL_CUSTOM:
      return c->d == 0 ? s->val : stream_call_obj(c->d, s->val);
    default:
      return s->val;
  }
}

static void stream_drain_and_feed_stream(int64_t stream_obj, jc_collect_state *down) {
  jc_stream *ss = stream_of(stream_obj);
  stream_check_terminal(ss);
  jc_eval *ev = eval_build(ss);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    collector_feed(down, stream_convert_raw(ss->kind, JC_SK_OBJ, v));
  }
}

/* ---------------------------------------------------------- parallel jobs */

#define SM_FOREACH 1
#define SM_COUNT 2
#define SM_REDUCE_ID 3
#define SM_REDUCE_OPT 4
#define SM_COLLECT 5
#define SM_LIST 6
#define SM_COLLECT3 7

typedef struct stream_job {
  jc_stream *s;
  int64_t start;
  int64_t end;
  int64_t spl;
  int32_t has_spl;
  int32_t mode;
  int64_t fn;
  int64_t identity;
  int64_t arg2;
  int64_t arg3;
  int64_t out;
  int64_t out_list;
  int64_t state;
  int64_t error;
  int32_t has;
  int32_t spawned;
} stream_job;

static int32_t stream_call_reduce_binary(int32_t kind, int64_t fn, int64_t a, int64_t b) {
  (void)kind;
  return (int32_t)(stream_binary_apply(fn, a, b));
}

static int64_t stream_reduce_step(int32_t kind, int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  switch (kind) {
    case JC_SK_INT: {
      void *p = stream_iface(fn, "java/util/function/IntBinaryOperator", "applyAsInt", "(II)I");
      return (int64_t)(int32_t)((int32_t (*)(int64_t, int32_t, int32_t))p)(fn, (int32_t)a, (int32_t)b);
    }
    case JC_SK_LONG: {
      void *p = stream_iface(fn, "java/util/function/LongBinaryOperator", "applyAsLong", "(JJ)J");
      return ((int64_t (*)(int64_t, int64_t, int64_t))p)(fn, a, b);
    }
    case JC_SK_DOUBLE: {
      void *p = stream_iface(fn, "java/util/function/DoubleBinaryOperator", "applyAsDouble", "(DD)D");
      return ((int64_t (*)(int64_t, int64_t, int64_t))p)(fn, a, b);
    }
    default: return stream_binary_apply(fn, a, b);
  }
}

static void stream_collect3_acc(int32_t kind, int64_t fn, int64_t container, int64_t v) {
  if (fn == 0) jc_throw_null();
  switch (kind) {
    case JC_SK_INT: {
      void *p = stream_iface(fn, "java/util/function/ObjIntConsumer", "accept", "(Ljava/lang/Object;I)V");
      ((void (*)(int64_t, int64_t, int32_t))p)(fn, container, (int32_t)v);
      break;
    }
    case JC_SK_LONG: {
      void *p = stream_iface(fn, "java/util/function/ObjLongConsumer", "accept", "(Ljava/lang/Object;J)V");
      ((void (*)(int64_t, int64_t, int64_t))p)(fn, container, v);
      break;
    }
    case JC_SK_DOUBLE: {
      void *p = stream_iface(fn, "java/util/function/ObjDoubleConsumer", "accept", "(Ljava/lang/Object;D)V");
      ((void (*)(int64_t, int64_t, int64_t))p)(fn, container, v);
      break;
    }
    default: stream_biaccept(fn, container, v); break;
  }
}

static void stream_worker_thunk(int64_t raw) {
  stream_job *j = (stream_job *)(intptr_t)raw;
  jc_stream *s = j->s;
  int32_t kind = s->kind;
  jc_eval *ev = eval_build_stream(s, j->start, j->end, j->spl, j->has_spl ? 1 : 0);
  if (j->mode == SM_COLLECT) {
    jc_collect_state *st = collect_state_new((jc_collector *)(intptr_t)j->fn);
    j->state = (int64_t)(intptr_t)st;
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      collector_feed(st, stream_convert_raw(kind, JC_SK_OBJ, v));
    }
    return;
  }
  if (j->mode == SM_COLLECT3) {
    int64_t container = stream_call_supplier(JC_SK_OBJ, j->identity);
    if (container == 0) jc_throw_null();
    j->out = container;
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      stream_collect3_acc(kind, j->fn, container, v);
    }
    return;
  }
  if (j->mode == SM_FOREACH) {
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      stream_call_consumer(kind, j->fn, v);
    }
    return;
  }
  if (j->mode == SM_LIST) {
    j->out_list = new_list_obj();
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      jc_list_add(j->out_list, v);
    }
    return;
  }
  if (j->mode == SM_COUNT) {
    int64_t n = 0;
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      n++;
    }
    j->out = n;
    return;
  }
  if (j->mode == SM_REDUCE_ID) {
    int64_t acc = j->identity;
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      acc = stream_reduce_step(kind, j->fn, acc, v);
    }
    j->out = acc;
    j->has = 1;
    return;
  }
  if (j->mode == SM_REDUCE_OPT) {
    int32_t has = 0;
    int64_t acc = 0;
    for (;;) {
      int64_t v;
      if (!eval_next(ev, &v)) break;
      if (!has) { acc = v; has = 1; }
      else acc = stream_reduce_step(kind, j->fn, acc, v);
    }
    j->out = acc;
    j->has = has;
    return;
  }
}

static void *stream_worker_main(void *arg) {
  stream_job *j = (stream_job *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_register_worker("ForkJoinPool.commonPool-worker");
  j->error = jc_catch_call1(stream_worker_thunk, (int64_t)(intptr_t)j);
  jc_thread_worker_exit();
  jc_safepoint_unregister_current();
  return NULL;
}

static int32_t stream_spawn_worker(pthread_t *tid, void *(*fn)(void *), void *arg) {
#ifndef JC_NO_GC
  return GC_pthread_create(tid, NULL, fn, arg);
#else
  return pthread_create(tid, NULL, fn, arg);
#endif
}
static void stream_join_worker(pthread_t tid) {
#ifndef JC_NO_GC
  GC_pthread_join(tid, NULL);
#else
  pthread_join(tid, NULL);
#endif
}

static int32_t stream_ops_parallel_safe(jc_stream *s) {
  for (int32_t i = 0; i < s->nops; i++) {
    int32_t k = s->ops[i].kind;
    if (k != JC_OP_MAP && k != JC_OP_FILTER && k != JC_OP_PEEK &&
        k != JC_OP_FLATMAP && k != JC_OP_BOXED && k != JC_OP_CONVERT) return 0;
  }
  return 1;
}

static int64_t stream_source_len(jc_stream *s, int32_t *known) {
  *known = 1;
  switch (s->source) {
    case JC_SRC_LIST: return ((jc_list *)(intptr_t)s->src_a)->size;
    case JC_SRC_ARRAY: return ((jc_array *)(intptr_t)s->src_a)->length;
    case JC_SRC_RANGE_I:
    case JC_SRC_RANGE_L: return s->src_b;
    default: *known = 0; return 0;
  }
}

static int64_t spliterator_trySplit_kind(int64_t spl, int32_t kind);
static int64_t spliterator_estimate_kind(int64_t spl, int32_t kind);

static int32_t stream_parallel_setup(jc_stream *s, stream_job **out_jobs) {
  *out_jobs = NULL;
  if (!s->parallel || !stream_ops_parallel_safe(s)) return 0;
  int32_t maxc = 4;
  if (s->source == JC_SRC_LIST || s->source == JC_SRC_ARRAY ||
      s->source == JC_SRC_RANGE_I || s->source == JC_SRC_RANGE_L) {
    int32_t known = 0;
    int64_t len = stream_source_len(s, &known);
    if (!known || len < 2) return 0;
    int32_t n = len < maxc ? (int32_t)len : maxc;
    stream_job *jobs = (stream_job *)GC_MALLOC(sizeof(stream_job) * (size_t)n);
    memset(jobs, 0, sizeof(stream_job) * (size_t)n);
    for (int32_t i = 0; i < n; i++) {
      jobs[i].s = s;
      jobs[i].start = (len * i) / n;
      jobs[i].end = (len * (i + 1)) / n;
    }
    *out_jobs = jobs;
    return n;
  }
  if (s->source == JC_SRC_SPLITERATOR) {
    int64_t spls[8];
    int32_t count = 1;
    spls[0] = s->src_a;
    for (int32_t pass = 0; pass < 2 && count < maxc; pass++) {
      int64_t next[8];
      int32_t nc = 0;
      int32_t progress = 0;
      for (int32_t i = 0; i < count; i++) {
        if (nc + 1 < maxc) {
          int64_t sub = spliterator_trySplit_kind(spls[i], s->elem_kind);
          if (sub != 0) {
            next[nc++] = sub;
            next[nc++] = spls[i];
            progress = 1;
            continue;
          }
        }
        next[nc++] = spls[i];
      }
      count = nc;
      for (int32_t i = 0; i < count; i++) spls[i] = next[i];
      if (!progress) break;
    }
    if (count < 2) return 0;
    stream_job *jobs = (stream_job *)GC_MALLOC(sizeof(stream_job) * (size_t)count);
    memset(jobs, 0, sizeof(stream_job) * (size_t)count);
    for (int32_t i = 0; i < count; i++) {
      jobs[i].s = s;
      jobs[i].has_spl = 1;
      jobs[i].spl = spls[i];
    }
    *out_jobs = jobs;
    return count;
  }
  return 0;
}

static void stream_exec_jobs(stream_job *jobs, int32_t n) {
  pthread_t tids[8];
  int32_t spawned[8];
  for (int32_t i = 0; i < n; i++) {
    jobs[i].error = 0;
    jobs[i].spawned = 0;
    spawned[i] = 0;
    if (i < 8 && stream_spawn_worker(&tids[i], stream_worker_main, &jobs[i]) == 0) {
      spawned[i] = 1;
      jobs[i].spawned = 1;
    } else {
      jobs[i].error = jc_catch_call1(stream_worker_thunk, (int64_t)(intptr_t)&jobs[i]);
    }
  }
  for (int32_t i = 0; i < n; i++) {
    if (spawned[i]) stream_join_worker(tids[i]);
  }
  for (int32_t i = 0; i < n; i++) {
    if (jobs[i].error != 0) jc_throw(jobs[i].error);
  }
}

static int32_t stream_try_parallel_list(jc_stream *s, int64_t *out_list) {
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n < 2) return 0;
  for (int32_t i = 0; i < n; i++) jobs[i].mode = SM_LIST;
  stream_exec_jobs(jobs, n);
  int64_t all = new_list_obj();
  for (int32_t i = 0; i < n; i++) {
    jc_list *part = (jc_list *)(intptr_t)jobs[i].out_list;
    for (int32_t j = 0; part != NULL && j < part->size; j++) jc_list_add(all, part->elems[j]);
  }
  *out_list = all;
  return 1;
}

/* ------------------------------------------------------------- terminals */

static int64_t stream_raw_list(jc_stream *s, int64_t o) {
  stream_check_terminal(s);
  int64_t parallel_list = 0;
  if (s != NULL && s->parallel && stream_try_parallel_list(s, &parallel_list)) return parallel_list;
  return stream_drain_raw(o, 0, -1, 0, 0);
}

void jc_stream_forEach(int64_t o, int64_t cons) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (cons == 0) jc_throw_null();
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n >= 2) {
    for (int32_t i = 0; i < n; i++) { jobs[i].mode = SM_FOREACH; jobs[i].fn = cons; }
    stream_exec_jobs(jobs, n);
    return;
  }
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    stream_call_consumer(s->kind, cons, v);
  }
}

void jc_stream_forEachOrdered(int64_t o, int64_t cons) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (cons == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    stream_call_consumer(s->kind, cons, v);
  }
}

int64_t jc_stream_count(int64_t o) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n >= 2) {
    for (int32_t i = 0; i < n; i++) jobs[i].mode = SM_COUNT;
    stream_exec_jobs(jobs, n);
    int64_t total = 0;
    for (int32_t i = 0; i < n; i++) total += jobs[i].out;
    return total;
  }
  jc_eval *ev = eval_build(s);
  int64_t count = 0;
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    count++;
  }
  return count;
}

int64_t jc_stream_reduce(int64_t o, int64_t identity, int64_t fn) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (fn == 0) jc_throw_null();
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n >= 2) {
    for (int32_t i = 0; i < n; i++) { jobs[i].mode = SM_REDUCE_ID; jobs[i].identity = identity; jobs[i].fn = fn; }
    stream_exec_jobs(jobs, n);
    int64_t acc = identity;
    for (int32_t i = 0; i < n; i++) acc = stream_reduce_step(s->kind, fn, acc, jobs[i].out);
    return acc;
  }
  jc_eval *ev = eval_build(s);
  int64_t acc = identity;
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    acc = stream_reduce_step(s->kind, fn, acc, v);
  }
  return acc;
}
int32_t jc_intstream_reduce(int64_t o, int32_t identity, int64_t fn) {
  return (int32_t)jc_stream_reduce(o, (int64_t)identity, fn);
}
int64_t jc_longstream_reduce(int64_t o, int64_t identity, int64_t fn) {
  return jc_stream_reduce(o, identity, fn);
}
int64_t jc_doublestream_reduce(int64_t o, int64_t identity, int64_t fn) {
  return jc_stream_reduce(o, identity, fn);
}

int64_t jc_stream_reduce_opt(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (fn == 0) jc_throw_null();
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n >= 2) {
    for (int32_t i = 0; i < n; i++) { jobs[i].mode = SM_REDUCE_OPT; jobs[i].fn = fn; }
    stream_exec_jobs(jobs, n);
    int32_t has = 0; int64_t acc = 0;
    for (int32_t i = 0; i < n; i++) {
      if (!jobs[i].has) continue;
      if (!has) { acc = jobs[i].out; has = 1; }
      else acc = stream_reduce_step(s->kind, fn, acc, jobs[i].out);
    }
    return has ? jc_optional_of(acc) : jc_optional_empty();
  }
  jc_eval *ev = eval_build(s);
  int32_t has = 0; int64_t acc = 0;
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (!has) { acc = v; has = 1; }
    else acc = stream_reduce_step(s->kind, fn, acc, v);
  }
  return has ? jc_optional_of(acc) : jc_optional_empty();
}
int64_t jc_intstream_reduce_opt(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (fn == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  int32_t has = 0; int32_t acc = 0;
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (!has) { acc = (int32_t)v; has = 1; }
    else acc = (int32_t)stream_reduce_step(JC_SK_INT, fn, acc, v);
  }
  return optional_int_new(acc, has);
}
int64_t jc_longstream_reduce_opt(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (fn == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  int32_t has = 0; int64_t acc = 0;
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (!has) { acc = v; has = 1; }
    else acc = stream_reduce_step(JC_SK_LONG, fn, acc, v);
  }
  return optional_long_new(acc, has);
}
int64_t jc_doublestream_reduce_opt(int64_t o, int64_t fn) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (fn == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  int32_t has = 0; int64_t acc = 0;
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (!has) { acc = v; has = 1; }
    else acc = stream_reduce_step(JC_SK_DOUBLE, fn, acc, v);
  }
  return optional_double_new(acc, has);
}

int64_t jc_stream_reduce3(int64_t o, int64_t identity, int64_t acc_fn, int64_t comb_fn) {
  jc_stream *s = stream_of(o);
  if (acc_fn == 0 || comb_fn == 0) jc_throw_null();
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  int64_t acc = identity;
  for (int32_t i = 0; i < l->size; i++) {
    acc = stream_merge_apply(acc_fn, acc, l->elems[i]);
  }
  return acc;
}

int64_t jc_stream_collect(int64_t o, int64_t coll) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  jc_collector *c = (jc_collector *)(intptr_t)collector_of(coll);
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n >= 2) {
    for (int32_t i = 0; i < n; i++) { jobs[i].mode = SM_COLLECT; jobs[i].fn = (int64_t)(intptr_t)c; }
    stream_exec_jobs(jobs, n);
    jc_collect_state *acc = (jc_collect_state *)(intptr_t)jobs[0].state;
    for (int32_t i = 1; i < n; i++) {
      collect_state_combine_into(acc, (jc_collect_state *)(intptr_t)jobs[i].state);
    }
    return collector_finish(acc);
  }
  jc_collect_state *st = collect_state_new(c);
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    collector_feed(st, stream_convert_raw(s->kind, JC_SK_OBJ, v));
  }
  return collector_finish(st);
}

int64_t jc_stream_collect3(int64_t o, int64_t supplier, int64_t acc_fn, int64_t comb_fn) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (supplier == 0 || acc_fn == 0 || comb_fn == 0) jc_throw_null();
  stream_job *jobs = NULL;
  int32_t n = stream_parallel_setup(s, &jobs);
  if (n >= 2) {
    for (int32_t i = 0; i < n; i++) {
      jobs[i].mode = SM_COLLECT3;
      jobs[i].identity = supplier;
      jobs[i].fn = acc_fn;
      jobs[i].arg2 = comb_fn;
    }
    stream_exec_jobs(jobs, n);
    int64_t acc = jobs[0].out;
    for (int32_t i = 1; i < n; i++) stream_biaccept(comb_fn, acc, jobs[i].out);
    return acc;
  }
  int64_t container = stream_call_supplier(JC_SK_OBJ, supplier);
  if (container == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    stream_collect3_acc(s->kind, acc_fn, container, v);
  }
  return container;
}

int32_t jc_stream_anyMatch(int64_t o, int64_t pred) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (pred == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (stream_call_pred(s->kind, pred, v)) return 1;
  }
  return 0;
}
int32_t jc_stream_allMatch(int64_t o, int64_t pred) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (pred == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (!stream_call_pred(s->kind, pred, v)) return 0;
  }
  return 1;
}
int32_t jc_stream_noneMatch(int64_t o, int64_t pred) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  if (pred == 0) jc_throw_null();
  jc_eval *ev = eval_build(s);
  for (;;) {
    int64_t v;
    if (!eval_next(ev, &v)) break;
    if (stream_call_pred(s->kind, pred, v)) return 0;
  }
  return 1;
}

int64_t jc_stream_findFirst(int64_t o) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  jc_eval *ev = eval_build(s);
  int64_t v;
  if (!eval_next(ev, &v)) return jc_optional_empty();
  return jc_optional_of(v);
}
int64_t jc_intstream_findFirst(int64_t o) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  jc_eval *ev = eval_build(s);
  int64_t v;
  if (!eval_next(ev, &v)) return optional_int_new(0, 0);
  return optional_int_new((int32_t)v, 1);
}
int64_t jc_longstream_findFirst(int64_t o) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  jc_eval *ev = eval_build(s);
  int64_t v;
  if (!eval_next(ev, &v)) return optional_long_new(0, 0);
  return optional_long_new(v, 1);
}
int64_t jc_doublestream_findFirst(int64_t o) {
  jc_stream *s = stream_of(o);
  stream_check_terminal(s);
  jc_eval *ev = eval_build(s);
  int64_t v;
  if (!eval_next(ev, &v)) return optional_double_new(0, 0);
  return optional_double_new(v, 1);
}

int64_t jc_stream_min_cmp(int64_t o, int64_t cmp) {
  jc_stream *s = stream_of(o);
  if (cmp == 0) jc_throw_null();
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return jc_optional_empty();
  int64_t best = l->elems[0];
  for (int32_t i = 1; i < l->size; i++) {
    if (stream_cmp_call(cmp, l->elems[i], best) < 0) best = l->elems[i];
  }
  return jc_optional_of(best);
}
int64_t jc_stream_max_cmp(int64_t o, int64_t cmp) {
  jc_stream *s = stream_of(o);
  if (cmp == 0) jc_throw_null();
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return jc_optional_empty();
  int64_t best = l->elems[0];
  for (int32_t i = 1; i < l->size; i++) {
    if (stream_cmp_call(cmp, l->elems[i], best) > 0) best = l->elems[i];
  }
  return jc_optional_of(best);
}

int64_t jc_intstream_minopt(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_int_new(0, 0);
  int32_t best = (int32_t)l->elems[0];
  for (int32_t i = 1; i < l->size; i++) { int32_t v = (int32_t)l->elems[i]; if (v < best) best = v; }
  return optional_int_new(best, 1);
}
int64_t jc_intstream_maxopt(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_int_new(0, 0);
  int32_t best = (int32_t)l->elems[0];
  for (int32_t i = 1; i < l->size; i++) { int32_t v = (int32_t)l->elems[i]; if (v > best) best = v; }
  return optional_int_new(best, 1);
}
int64_t jc_longstream_minopt(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_long_new(0, 0);
  int64_t best = l->elems[0];
  for (int32_t i = 1; i < l->size; i++) if (l->elems[i] < best) best = l->elems[i];
  return optional_long_new(best, 1);
}
int64_t jc_longstream_maxopt(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_long_new(0, 0);
  int64_t best = l->elems[0];
  for (int32_t i = 1; i < l->size; i++) if (l->elems[i] > best) best = l->elems[i];
  return optional_long_new(best, 1);
}
int64_t jc_doublestream_minopt(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_double_new(0, 0);
  int64_t best = l->elems[0];
  for (int32_t i = 1; i < l->size; i++) if (stream_cmp_raw(JC_SK_DOUBLE, l->elems[i], best) < 0) best = l->elems[i];
  return optional_double_new(best, 1);
}
int64_t jc_doublestream_maxopt(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_double_new(0, 0);
  int64_t best = l->elems[0];
  for (int32_t i = 1; i < l->size; i++) if (stream_cmp_raw(JC_SK_DOUBLE, l->elems[i], best) > 0) best = l->elems[i];
  return optional_double_new(best, 1);
}

int32_t jc_intstream_sum(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  uint32_t acc = 0;
  for (int32_t i = 0; i < l->size; i++) acc += (uint32_t)(int32_t)l->elems[i];
  return (int32_t)acc;
}
int64_t jc_longstream_sum(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  uint64_t acc = 0;
  for (int32_t i = 0; i < l->size; i++) acc += (uint64_t)l->elems[i];
  return (int64_t)acc;
}
int64_t jc_doublestream_sum(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  double acc = 0.0;
  for (int32_t i = 0; i < l->size; i++) acc += d_of_bits(l->elems[i]);
  return bits_of_d(acc);
}

int64_t jc_stream_average(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (l->size == 0) return optional_double_new(0, 0);
  double sum = 0.0;
  if (s->kind == JC_SK_INT) {
    for (int32_t i = 0; i < l->size; i++) sum += (double)(int32_t)l->elems[i];
  } else if (s->kind == JC_SK_LONG) {
    for (int32_t i = 0; i < l->size; i++) sum += (double)l->elems[i];
  } else {
    for (int32_t i = 0; i < l->size; i++) sum += d_of_bits(l->elems[i]);
  }
  return optional_double_new(bits_of_d(sum / (double)l->size), 1);
}

int64_t jc_stream_summaryStatistics(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  if (s->kind == JC_SK_INT) {
    int64_t st = jc_intstats_new();
    for (int32_t i = 0; i < l->size; i++) jc_intstats_accept(st, (int32_t)l->elems[i]);
    return st;
  }
  if (s->kind == JC_SK_LONG) {
    int64_t st = jc_longstats_new();
    for (int32_t i = 0; i < l->size; i++) jc_longstats_accept(st, l->elems[i]);
    return st;
  }
  int64_t st = jc_doublestats_new();
  for (int32_t i = 0; i < l->size; i++) jc_doublestats_accept(st, l->elems[i]);
  return st;
}

int64_t jc_stream_toArray(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/Object;"), l->size, 8);
  if (l->size) memcpy(a->data, l->elems, sizeof(int64_t) * (size_t)l->size);
  return (int64_t)(intptr_t)a;
}
int64_t jc_stream_toArray_fill(int64_t o, int64_t arr) {
  if (arr == 0) return jc_stream_toArray(o);
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  return jc_list_to_array(list, arr);
}
int64_t jc_stream_toArray_gen(int64_t o, int64_t intfn) {
  if (intfn == 0) jc_throw_null();
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  void *p = stream_iface(intfn, "java/util/function/IntFunction", "apply", "(I)Ljava/lang/Object;");
  int64_t arr = ((int64_t (*)(int64_t, int32_t))p)(intfn, l->size);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t n = l->size < a->length ? l->size : a->length;
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) elems[i] = l->elems[i];
  return arr;
}
int64_t jc_stream_toList(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  return jc_collections_unmodifiable_list(list);
}
int64_t jc_intstream_toArray(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[I"), l->size, 4);
  int32_t *data = (int32_t *)a->data;
  for (int32_t i = 0; i < l->size; i++) data[i] = (int32_t)l->elems[i];
  return (int64_t)(intptr_t)a;
}
int64_t jc_longstream_toArray(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[J"), l->size, 8);
  int64_t *data = (int64_t *)a->data;
  for (int32_t i = 0; i < l->size; i++) data[i] = l->elems[i];
  return (int64_t)(intptr_t)a;
}
int64_t jc_doublestream_toArray(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  jc_list *l = (jc_list *)(intptr_t)list;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[D"), l->size, 8);
  int64_t *data = (int64_t *)a->data;
  for (int32_t i = 0; i < l->size; i++) data[i] = l->elems[i];
  return (int64_t)(intptr_t)a;
}
int64_t jc_intstream_boxed(int64_t o) { return jc_stream_boxed(o); }

int64_t jc_stream_onClose(int64_t o, int64_t runnable) {
  jc_stream *s = stream_of(o);
  stream_check_link(s);
  if (runnable == 0) jc_throw_null();
  jc_stream *root = stream_root(s);
  if (root->close_handlers == 0) root->close_handlers = new_list_obj();
  jc_list_add(root->close_handlers, runnable);
  return o;
}
void jc_stream_close(int64_t o) {
  jc_stream *s = stream_of(o);
  jc_stream *root = stream_root(s);
  s->consumed = 1;
  if (root == s) s->source_closed = 1;
  if (root->close_handlers == 0) return;
  jc_list *l = (jc_list *)(intptr_t)root->close_handlers;
  for (int32_t i = l->size - 1; i >= 0; i--) {
    int64_t runnable = l->elems[i];
    void *p = stream_iface(runnable, "java/lang/Runnable", "run", "()V");
    ((void (*)(int64_t))p)(runnable);
  }
  l->size = 0;
}

/* ----------------------------------------------------------- spliterators */

#define JC_SPLIT_LIST 0
#define JC_SPLIT_ARRAY 1
#define JC_SPLIT_ITER 2

typedef struct jc_spliterator {
  int32_t kind;
  int32_t chars;
  int32_t mode;
  int32_t _pad;
  int64_t size;
  int64_t source;
  int64_t pos;
  int64_t end;
  int64_t cmp;
  int64_t sink;
} jc_spliterator;

static int32_t is_our_spliterator(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "jc/SpliteratorImpl") == 0;
}

static jc_spliterator *spliterator_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_spliterator *sp = *(jc_spliterator **)((char *)(intptr_t)o + 8);
  if (sp == NULL) jc_throw_null();
  return sp;
}

static int64_t spliterator_new_obj(int32_t kind, int64_t source, int64_t pos, int64_t end,
                                    int32_t chars, int32_t mode, int64_t cmp) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/SpliteratorImpl"));
  jc_spliterator *sp = (jc_spliterator *)GC_MALLOC(sizeof(jc_spliterator));
  memset(sp, 0, sizeof *sp);
  sp->kind = kind;
  sp->chars = chars;
  sp->mode = mode;
  sp->source = source;
  sp->pos = pos;
  sp->end = end;
  sp->size = end >= pos ? end - pos : 0;
  sp->cmp = cmp;
  *(jc_spliterator **)((char *)o + 8) = sp;
  return (int64_t)(intptr_t)o;
}

static int32_t spliterator_has_next_any(int64_t iter) {
  if (iter == 0) jc_throw_null();
  void *p = jc_itab_lookup(jc_class_of(iter), jc_class_for_name("java/util/Iterator"),
                           "hasNext", "()Z");
  return ((int32_t (*)(int64_t))p)(iter);
}

static int64_t spliterator_iter_next_obj(int64_t iter) {
  void *p = jc_itab_lookup(jc_class_of(iter), jc_class_for_name("java/util/Iterator"),
                           "next", "()Ljava/lang/Object;");
  return ((int64_t (*)(int64_t))p)(iter);
}

static int32_t spliterator_iter_next_int(int64_t iter) {
  void *p = jc_itab_lookup(jc_class_of(iter), jc_class_for_name("java/util/PrimitiveIterator$OfInt"),
                           "nextInt", "()I");
  return ((int32_t (*)(int64_t))p)(iter);
}
static int64_t spliterator_iter_next_long(int64_t iter) {
  void *p = jc_itab_lookup(jc_class_of(iter), jc_class_for_name("java/util/PrimitiveIterator$OfLong"),
                           "nextLong", "()J");
  return ((int64_t (*)(int64_t))p)(iter);
}
static int64_t spliterator_iter_next_double(int64_t iter) {
  void *p = jc_itab_lookup(jc_class_of(iter), jc_class_for_name("java/util/PrimitiveIterator$OfDouble"),
                           "nextDouble", "()D");
  return ((int64_t (*)(int64_t))p)(iter);
}

static int32_t spliterator_next_own(jc_spliterator *sp, int64_t *out) {
  if (sp->mode == JC_SPLIT_LIST) {
    if (sp->pos >= sp->end) return 0;
    jc_list *l = (jc_list *)(intptr_t)sp->source;
    *out = l->elems[sp->pos++];
    if (sp->size > 0) sp->size--;
    return 1;
  }
  if (sp->mode == JC_SPLIT_ARRAY) {
    if (sp->pos >= sp->end) return 0;
    jc_array *a = (jc_array *)(intptr_t)sp->source;
    char *p = a->data + (size_t)sp->pos * (size_t)a->elem_size;
    switch (sp->kind) {
      case JC_SK_INT: *out = (int64_t)*(int32_t *)p; break;
      case JC_SK_LONG: *out = *(int64_t *)p; break;
      case JC_SK_DOUBLE: *out = *(int64_t *)p; break;
      default: *out = *(int64_t *)p; break;
    }
    sp->pos++;
    if (sp->size > 0) sp->size--;
    return 1;
  }
  if (sp->size == 0) return 0;
  if (!spliterator_has_next_any(sp->source)) return 0;
  if (sp->kind == JC_SK_OBJ) *out = spliterator_iter_next_obj(sp->source);
  else if (sp->kind == JC_SK_INT) *out = (int64_t)spliterator_iter_next_int(sp->source);
  else if (sp->kind == JC_SK_LONG) *out = spliterator_iter_next_long(sp->source);
  else *out = spliterator_iter_next_double(sp->source);
  if (sp->size > 0) sp->size--;
  return 1;
}

static int64_t spliterator_sink_new(int32_t kind) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/SpliteratorSink"));
  jc_spliterator *s = (jc_spliterator *)GC_MALLOC(sizeof(jc_spliterator));
  memset(s, 0, sizeof *s);
  s->kind = kind;
  *(jc_spliterator **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

static int32_t spliterator_user_pull(int64_t spl, int32_t kind, int64_t *out) {
  int64_t sink = spliterator_sink_new(kind);
  int32_t got;
  jc_spliterator *ss = spliterator_of(sink);
  if (kind == JC_SK_OBJ) {
    void *p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator"),
                             "tryAdvance", "(Ljava/util/function/Consumer;)Z");
    got = ((int32_t (*)(int64_t, int64_t))p)(spl, sink);
  } else if (kind == JC_SK_INT) {
    void *p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator$OfInt"),
                             "tryAdvance", "(Ljava/util/function/IntConsumer;)Z");
    got = ((int32_t (*)(int64_t, int64_t))p)(spl, sink);
  } else if (kind == JC_SK_LONG) {
    void *p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator$OfLong"),
                             "tryAdvance", "(Ljava/util/function/LongConsumer;)Z");
    got = ((int32_t (*)(int64_t, int64_t))p)(spl, sink);
  } else {
    void *p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator$OfDouble"),
                             "tryAdvance", "(Ljava/util/function/DoubleConsumer;)Z");
    got = ((int32_t (*)(int64_t, int64_t))p)(spl, sink);
  }
  if (!got) return 0;
  *out = ss->source;
  return 1;
}

static int32_t spliterator_pull_raw(int64_t spl, int32_t kind, int64_t *out) {
  if (spl == 0) jc_throw_null();
  if (is_our_spliterator(spl)) {
    jc_spliterator *sp = spliterator_of(spl);
    int64_t v;
    if (!spliterator_next_own(sp, &v)) return 0;
    *out = stream_convert_raw(sp->kind, kind, v);
    return 1;
  }
  return spliterator_user_pull(spl, kind, out);
}

static int32_t jc_spliter_iter_has_next(jc_iter *it) {
  if (!it->hasCache) {
    int64_t v = 0;
    if (!spliterator_pull_raw(it->owner, it->iter_kind, &v)) {
      it->hasCache = 0;
      return 0;
    }
    it->cache = v;
    it->hasCache = 1;
  }
  return 1;
}

static int64_t jc_spliter_iter_next_boxed(jc_iter *it) {
  if (!jc_spliter_iter_has_next(it)) stream_throw_nse();
  int64_t v = it->cache;
  it->hasCache = 0;
  return stream_box_raw(it->iter_kind, v);
}

int64_t jc_spliterator_sink_get(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k == NULL || strcmp(k->name, "jc/SpliteratorSink") != 0) return 0;
  jc_spliterator *s = *(jc_spliterator **)((char *)(intptr_t)o + 8);
  return s ? s->source : 0;
}
void jc_spliterator_sink_accept_obj(int64_t o, int64_t v) {
  jc_spliterator *s = *(jc_spliterator **)((char *)(intptr_t)o + 8);
  if (s) { s->source = v; s->pos = 1; }
}
void jc_spliterator_sink_accept_int(int64_t o, int32_t v) {
  jc_spliterator *s = *(jc_spliterator **)((char *)(intptr_t)o + 8);
  if (s) { s->source = (int64_t)v; s->pos = 1; }
}
void jc_spliterator_sink_accept_long(int64_t o, int64_t v) {
  jc_spliterator *s = *(jc_spliterator **)((char *)(intptr_t)o + 8);
  if (s) { s->source = v; s->pos = 1; }
}
void jc_spliterator_sink_accept_double(int64_t o, int64_t v) {
  jc_spliterator *s = *(jc_spliterator **)((char *)(intptr_t)o + 8);
  if (s) { s->source = v; s->pos = 1; }
}

static int64_t spliterator_trySplit_kind(int64_t spl, int32_t kind) {
  if (spl == 0) jc_throw_null();
  if (is_our_spliterator(spl)) {
    jc_spliterator *sp = spliterator_of(spl);
    if (sp->mode == JC_SPLIT_LIST || sp->mode == JC_SPLIT_ARRAY) {
      if (sp->end - sp->pos <= 1) return 0;
      int64_t mid = sp->pos + (sp->end - sp->pos) / 2;
      int64_t sub = spliterator_new_obj(sp->kind, sp->source, sp->pos, mid, sp->chars, sp->mode, sp->cmp);
      sp->pos = mid;
      sp->size = sp->end - mid;
      return sub;
    }
    if (sp->size == 1) return 0;
    int64_t n = sp->size > 0 ? sp->size / 2 : 1024;
    if (n > 1024) n = 1024;
    if (n <= 0) return 0;
    int64_t buf = new_list_obj();
    for (int64_t i = 0; i < n; i++) {
      int64_t v;
      if (!spliterator_next_own(sp, &v)) break;
      jc_list_add(buf, v);
    }
    int64_t got = ((jc_list *)(intptr_t)buf)->size;
    if (got == 0) return 0;
    return spliterator_new_obj(sp->kind, buf, 0, got, sp->chars, JC_SPLIT_LIST, sp->cmp);
  }
  void *p;
  if (kind == JC_SK_INT) {
    p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator$OfInt"),
                       "trySplit", "()Ljava/util/Spliterator$OfInt;");
  } else if (kind == JC_SK_LONG) {
    p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator$OfLong"),
                       "trySplit", "()Ljava/util/Spliterator$OfLong;");
  } else if (kind == JC_SK_DOUBLE) {
    p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator$OfDouble"),
                       "trySplit", "()Ljava/util/Spliterator$OfDouble;");
  } else {
    p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator"),
                       "trySplit", "()Ljava/util/Spliterator;");
  }
  return ((int64_t (*)(int64_t))p)(spl);
}

int64_t jc_spliterator_trySplit(int64_t o) { return spliterator_trySplit_kind(o, JC_SK_OBJ); }
int64_t jc_spliterator_trySplit_int(int64_t o) { return spliterator_trySplit_kind(o, JC_SK_INT); }
int64_t jc_spliterator_trySplit_long(int64_t o) { return spliterator_trySplit_kind(o, JC_SK_LONG); }
int64_t jc_spliterator_trySplit_double(int64_t o) { return spliterator_trySplit_kind(o, JC_SK_DOUBLE); }

static int64_t spliterator_estimate_kind(int64_t spl, int32_t kind) {
  if (spl == 0) jc_throw_null();
  if (is_our_spliterator(spl)) {
    jc_spliterator *sp = spliterator_of(spl);
    if (sp->size >= 0) return sp->size;
    return 9223372036854775807LL;
  }
  (void)kind;
  void *p = jc_itab_lookup(jc_class_of(spl), jc_class_for_name("java/util/Spliterator"),
                           "estimateSize", "()J");
  return ((int64_t (*)(int64_t))p)(spl);
}
int64_t jc_spliterator_estimateSize(int64_t o) { return spliterator_estimate_kind(o, JC_SK_OBJ); }

int32_t jc_spliterator_characteristics(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_our_spliterator(o)) return spliterator_of(o)->chars;
  void *p = jc_itab_lookup(jc_class_of(o), jc_class_for_name("java/util/Spliterator"),
                           "characteristics", "()I");
  return ((int32_t (*)(int64_t))p)(o);
}
int64_t jc_spliterator_getExactSizeIfKnown(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_our_spliterator(o)) {
    jc_spliterator *sp = spliterator_of(o);
    return (sp->chars & 64) ? sp->size : -1;
  }
  void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator"),
                               "getExactSizeIfKnown", "()J");
  if (p != NULL) return ((int64_t (*)(int64_t))p)(o);
  if (jc_spliterator_characteristics(o) & 64) return jc_spliterator_estimateSize(o);
  return -1;
}
int32_t jc_spliterator_hasCharacteristics(int64_t o, int32_t mask) {
  if (o == 0) jc_throw_null();
  if (is_our_spliterator(o)) return (spliterator_of(o)->chars & mask) == mask;
  void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator"),
                               "hasCharacteristics", "(I)Z");
  if (p != NULL) return ((int32_t (*)(int64_t, int32_t))p)(o, mask);
  return (jc_spliterator_characteristics(o) & mask) == mask;
}
int64_t jc_spliterator_getComparator(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_our_spliterator(o)) {
    jc_spliterator *sp = spliterator_of(o);
    if (!(sp->chars & 4)) jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "not SORTED");
    return sp->cmp;
  }
  void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator"),
                               "getComparator", "()Ljava/util/Comparator;");
  if (p != NULL) return ((int64_t (*)(int64_t))p)(o);
  if (!(jc_spliterator_characteristics(o) & 4)) jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "not SORTED");
  return 0;
}

int32_t jc_spliterator_tryAdvance(int64_t o, int64_t cons) {
  if (o == 0) jc_throw_null();
  if (cons == 0) jc_throw_null();
  if (is_our_spliterator(o)) {
    int64_t v;
    if (!spliterator_pull_raw(o, spliterator_of(o)->kind, &v)) return 0;
    stream_call_consumer(JC_SK_OBJ, cons, stream_box_raw(spliterator_of(o)->kind, v));
    return 1;
  }
  void *p = jc_itab_lookup(jc_class_of(o), jc_class_for_name("java/util/Spliterator"),
                           "tryAdvance", "(Ljava/util/function/Consumer;)Z");
  return ((int32_t (*)(int64_t, int64_t))p)(o, cons);
}
int32_t jc_spliterator_tryAdvance_int(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (is_our_spliterator(o)) {
    int64_t v;
    if (!spliterator_pull_raw(o, JC_SK_INT, &v)) return 0;
    stream_call_consumer(JC_SK_INT, cons, v);
    return 1;
  }
  void *p = jc_itab_lookup(jc_class_of(o), jc_class_for_name("java/util/Spliterator$OfInt"),
                           "tryAdvance", "(Ljava/util/function/IntConsumer;)Z");
  return ((int32_t (*)(int64_t, int64_t))p)(o, cons);
}
int32_t jc_spliterator_tryAdvance_long(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (is_our_spliterator(o)) {
    int64_t v;
    if (!spliterator_pull_raw(o, JC_SK_LONG, &v)) return 0;
    stream_call_consumer(JC_SK_LONG, cons, v);
    return 1;
  }
  void *p = jc_itab_lookup(jc_class_of(o), jc_class_for_name("java/util/Spliterator$OfLong"),
                           "tryAdvance", "(Ljava/util/function/LongConsumer;)Z");
  return ((int32_t (*)(int64_t, int64_t))p)(o, cons);
}
int32_t jc_spliterator_tryAdvance_double(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (is_our_spliterator(o)) {
    int64_t v;
    if (!spliterator_pull_raw(o, JC_SK_DOUBLE, &v)) return 0;
    stream_call_consumer(JC_SK_DOUBLE, cons, v);
    return 1;
  }
  void *p = jc_itab_lookup(jc_class_of(o), jc_class_for_name("java/util/Spliterator$OfDouble"),
                           "tryAdvance", "(Ljava/util/function/DoubleConsumer;)Z");
  return ((int32_t (*)(int64_t, int64_t))p)(o, cons);
}

void jc_spliterator_forEachRemaining(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (!is_our_spliterator(o)) {
    void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator"),
                                 "forEachRemaining", "(Ljava/util/function/Consumer;)V");
    if (p != NULL) { ((void (*)(int64_t, int64_t))p)(o, cons); return; }
  }
  while (jc_spliterator_tryAdvance(o, cons)) {}
}
void jc_spliterator_forEachRemaining_int(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (!is_our_spliterator(o)) {
    void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator$OfInt"),
                                 "forEachRemaining", "(Ljava/util/function/IntConsumer;)V");
    if (p != NULL) { ((void (*)(int64_t, int64_t))p)(o, cons); return; }
  }
  while (jc_spliterator_tryAdvance_int(o, cons)) {}
}
void jc_spliterator_forEachRemaining_long(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (!is_our_spliterator(o)) {
    void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator$OfLong"),
                                 "forEachRemaining", "(Ljava/util/function/LongConsumer;)V");
    if (p != NULL) { ((void (*)(int64_t, int64_t))p)(o, cons); return; }
  }
  while (jc_spliterator_tryAdvance_long(o, cons)) {}
}
void jc_spliterator_forEachRemaining_double(int64_t o, int64_t cons) {
  if (o == 0 || cons == 0) jc_throw_null();
  if (!is_our_spliterator(o)) {
    void *p = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/util/Spliterator$OfDouble"),
                                 "forEachRemaining", "(Ljava/util/function/DoubleConsumer;)V");
    if (p != NULL) { ((void (*)(int64_t, int64_t))p)(o, cons); return; }
  }
  while (jc_spliterator_tryAdvance_double(o, cons)) {}
}

/* ------------------------------------------------------- Spliterators API */

int64_t jc_spliterators_empty(int32_t kind) {
  int64_t list = new_list_obj();
  return spliterator_new_obj(kind, list, 0, 0, 64 | 16384, JC_SPLIT_LIST, 0);
}
int64_t jc_spliterators_empty_obj(void) { return jc_spliterators_empty(JC_SK_OBJ); }
int64_t jc_spliterators_empty_int(void) { return jc_spliterators_empty(JC_SK_INT); }
int64_t jc_spliterators_empty_long(void) { return jc_spliterators_empty(JC_SK_LONG); }
int64_t jc_spliterators_empty_double(void) { return jc_spliterators_empty(JC_SK_DOUBLE); }

static int64_t spliterators_array_common(int64_t arr, int32_t from, int32_t to, int32_t chars, int32_t kind) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from < 0 || to > a->length || from > to) {
    jc_throw_class(jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException"), "spliterator range");
  }
  return spliterator_new_obj(kind, arr, from, to, chars | 64 | 16384, JC_SPLIT_ARRAY, 0);
}
int64_t jc_spliterators_array2(int64_t arr, int32_t chars, int32_t kind) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  return spliterators_array_common(arr, 0, a->length, chars, kind);
}
int64_t jc_spliterators_array4(int64_t arr, int32_t from, int32_t to, int32_t chars, int32_t kind) {
  return spliterators_array_common(arr, from, to, chars, kind);
}
int64_t jc_spliterators_collection(int64_t coll, int32_t chars) {
  int64_t list = coll_to_list(coll);
  int32_t n = ((jc_list *)(intptr_t)list)->size;
  return spliterator_new_obj(JC_SK_OBJ, list, 0, n, chars | 64 | 16384, JC_SPLIT_LIST, 0);
}
int64_t jc_coll_spliterator(int64_t coll) {
  if (coll == 0) jc_throw_null();
  jc_class *k = jc_class_of(coll);
  int32_t is_set = k != NULL && strstr(k->name, "Set") != NULL;
  int32_t chars = is_set ? (1 | 64) : (16 | 64 | 16384);
  int64_t list = coll_to_list(coll);
  int32_t n = ((jc_list *)(intptr_t)list)->size;
  return spliterator_new_obj(JC_SK_OBJ, list, 0, n, chars, JC_SPLIT_LIST, 0);
}
int64_t jc_spliterators_iterator_src(int64_t iter, int64_t size, int32_t chars, int32_t kind) {
  if (iter == 0) jc_throw_null();
  int64_t obj = spliterator_new_obj(kind, iter, 0, 0, chars | (size >= 0 ? 64 : 0), JC_SPLIT_ITER, 0);
  jc_spliterator *sp = spliterator_of(obj);
  sp->size = size;
  return obj;
}
int64_t jc_spliterators_iterator_unknown(int64_t iter, int32_t chars, int32_t kind) {
  return jc_spliterators_iterator_src(iter, -1, chars, kind);
}
static int64_t spliterator_iterator_kind(int64_t spl, int32_t kind) {
  if (spl == 0) jc_throw_null();
  int64_t obj = iter_new("jc/SpliteratorIterator", 4, spl);
  jc_iter *it = iter_of(obj);
  it->iter_kind = kind;
  return obj;
}
int64_t jc_spliterators_iterator(int64_t spl) { return spliterator_iterator_kind(spl, JC_SK_OBJ); }
int64_t jc_spliterators_iterator_int(int64_t spl) { return spliterator_iterator_kind(spl, JC_SK_INT); }
int64_t jc_spliterators_iterator_long(int64_t spl) { return spliterator_iterator_kind(spl, JC_SK_LONG); }
int64_t jc_spliterators_iterator_double(int64_t spl) { return spliterator_iterator_kind(spl, JC_SK_DOUBLE); }
int64_t jc_stream_iterator(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  int32_t n = ((jc_list *)(intptr_t)list)->size;
  int64_t spl = spliterator_new_obj(s->kind, list, 0, n, 16 | 64 | 16384, JC_SPLIT_LIST, 0);
  return spliterator_iterator_kind(spl, s->kind);
}
int64_t jc_stream_spliterator(int64_t o) {
  jc_stream *s = stream_of(o);
  int64_t list = stream_raw_list(s, o);
  int32_t n = ((jc_list *)(intptr_t)list)->size;
  int32_t chars = 16 | 64 | 16384;
  if (s->nops == 0 && (s->source == JC_SRC_RANGE_I || s->source == JC_SRC_RANGE_L)) {
    chars |= 1 | 4 | 256 | 1024;
  }
  for (int32_t i = 0; i < s->nops; i++) {
    int32_t k = s->ops[i].kind;
    if (k == JC_OP_SORTED) chars |= 4;
    if (k == JC_OP_DISTINCT) { chars |= 1; chars &= ~(64 | 16384); }
    if (k == JC_OP_FILTER || k == JC_OP_FLATMAP || k == JC_OP_TAKEWHILE || k == JC_OP_DROPWHILE ||
        k == JC_OP_LIMIT || k == JC_OP_SKIP) chars &= ~(64 | 16384);
  }
  return spliterator_new_obj(s->kind, list, 0, n, chars, JC_SPLIT_LIST, 0);
}

/* ----------------------------------------------------- primitive iterators */

void jc_primiter_forEachRemaining_int(int64_t o, int64_t cons) {
  if (cons == 0) jc_throw_null();
  while (jc_iter_hasNext(o)) {
    int32_t v = jc_primiter_nextInt(o);
    void *p = stream_iface(cons, "java/util/function/IntConsumer", "accept", "(I)V");
    ((void (*)(int64_t, int32_t))p)(cons, v);
  }
}
void jc_primiter_forEachRemaining_long(int64_t o, int64_t cons) {
  if (cons == 0) jc_throw_null();
  while (jc_iter_hasNext(o)) {
    int64_t v = jc_primiter_nextLong(o);
    void *p = stream_iface(cons, "java/util/function/LongConsumer", "accept", "(J)V");
    ((void (*)(int64_t, int64_t))p)(cons, v);
  }
}
void jc_primiter_forEachRemaining_double(int64_t o, int64_t cons) {
  if (cons == 0) jc_throw_null();
  while (jc_iter_hasNext(o)) {
    int64_t v = jc_primiter_nextDouble(o);
    void *p = stream_iface(cons, "java/util/function/DoubleConsumer", "accept", "(D)V");
    ((void (*)(int64_t, int64_t))p)(cons, v);
  }
}
void jc_iter_forEachRemaining(int64_t o, int64_t cons) {
  if (cons == 0) jc_throw_null();
  while (jc_iter_hasNext(o)) {
    int64_t v = jc_iter_next(o);
    stream_call_accept_obj(cons, v);
  }
}
int32_t jc_primiter_nextInt(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iter *it = iter_of(o);
  if (it->kind == 4) {
    if (!jc_iter_hasNext(o)) stream_throw_nse();
    int32_t v = (int32_t)it->cache;
    it->hasCache = 0;
    return v;
  }
  return (int32_t)jc_iter_next(o);
}
int64_t jc_primiter_nextLong(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iter *it = iter_of(o);
  if (it->kind == 4) {
    if (!jc_iter_hasNext(o)) stream_throw_nse();
    int64_t v = it->cache;
    it->hasCache = 0;
    return v;
  }
  return jc_unbox(jc_iter_next(o));
}
int64_t jc_primiter_nextDouble(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iter *it = iter_of(o);
  if (it->kind == 4) {
    if (!jc_iter_hasNext(o)) stream_throw_nse();
    int64_t v = it->cache;
    it->hasCache = 0;
    return v;
  }
  return jc_unbox(jc_iter_next(o));
}

/* ------------------------------------------------------------- builders */

typedef struct jc_builder {
  int32_t kind;
  int32_t _pad;
  int64_t list;
} jc_builder;

static jc_builder *builder_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_builder *b = *(jc_builder **)((char *)(intptr_t)o + 8);
  if (b == NULL) jc_throw_null();
  return b;
}
int64_t jc_stream_builder_new(int32_t kind) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/StreamBuilderImpl"));
  jc_builder *b = (jc_builder *)GC_MALLOC(sizeof(jc_builder));
  b->kind = kind;
  b->list = new_list_obj();
  *(jc_builder **)((char *)o + 8) = b;
  return (int64_t)(intptr_t)o;
}
void jc_stream_builder_accept_obj(int64_t o, int64_t v) { jc_list_add(builder_of(o)->list, v); }
void jc_stream_builder_accept_int(int64_t o, int32_t v) { jc_list_add(builder_of(o)->list, (int64_t)v); }
void jc_stream_builder_accept_long(int64_t o, int64_t v) { jc_list_add(builder_of(o)->list, v); }
void jc_stream_builder_accept_double(int64_t o, int64_t v) { jc_list_add(builder_of(o)->list, v); }
int64_t jc_stream_builder_build(int64_t o) {
  jc_builder *b = builder_of(o);
  int64_t copy = new_list_obj();
  jc_list *l = (jc_list *)(intptr_t)b->list;
  for (int32_t i = 0; i < l->size; i++) jc_list_add(copy, l->elems[i]);
  return stream_from_raw_list(copy, b->kind);
}

/* ---------------------------------------------------------- StreamSupport */

int64_t jc_streamsupport_stream_kind(int64_t spl, int32_t parallel, int32_t kind) {
  if (spl == 0) jc_throw_null();
  int64_t o = stream_alloc(kind);
  jc_stream *s = stream_of(o);
  s->source = JC_SRC_SPLITERATOR;
  s->src_a = spl;
  s->parallel = parallel ? 1 : 0;
  return o;
}
int64_t jc_streamsupport_stream(int64_t spl, int32_t parallel) {
  return jc_streamsupport_stream_kind(spl, parallel, JC_SK_OBJ);
}
int64_t jc_streamsupport_intStream(int64_t spl, int32_t parallel) {
  return jc_streamsupport_stream_kind(spl, parallel, JC_SK_INT);
}
int64_t jc_streamsupport_longStream(int64_t spl, int32_t parallel) {
  return jc_streamsupport_stream_kind(spl, parallel, JC_SK_LONG);
}
int64_t jc_streamsupport_doubleStream(int64_t spl, int32_t parallel) {
  return jc_streamsupport_stream_kind(spl, parallel, JC_SK_DOUBLE);
}
int64_t jc_streamsupport_stream_supplier(int64_t supplier, int32_t chars, int32_t parallel, int32_t kind) {
  (void)chars;
  if (supplier == 0) jc_throw_null();
  int64_t spl = stream_call_supplier(JC_SK_OBJ, supplier);
  if (spl == 0) jc_throw_null();
  return jc_streamsupport_stream_kind(spl, parallel, kind);
}

/* --------------------------------------------- W4 BitSet / EnumMap / EnumSet */

typedef struct jc_bitset {
  jc_class *klass;
  int32_t nwords;
  int32_t cap;
  uint64_t *bits;
} jc_bitset;

void jc_bitset_clear_bit(int64_t o, int32_t bit);
void jc_bitset_clear_range(int64_t o, int32_t from, int32_t to);

static jc_bitset *bitset_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_bitset *)(intptr_t)o;
}

static void bitset_ensure(jc_bitset *b, int32_t words) {
  if (words <= b->cap) {
    if (words > b->nwords) b->nwords = words;
    return;
  }
  int32_t cap = b->cap ? b->cap : 1;
  while (cap < words) cap *= 2;
  uint64_t *bits = (uint64_t *)GC_MALLOC_ATOMIC(sizeof(uint64_t) * (size_t)cap);
  memset(bits, 0, sizeof(uint64_t) * (size_t)cap);
  if (b->cap > 0 && b->bits != NULL) memcpy(bits, b->bits, sizeof(uint64_t) * (size_t)b->cap);
  b->bits = bits;
  b->cap = cap;
  if (words > b->nwords) b->nwords = words;
}

int64_t jc_bitset_init(int64_t o, int32_t nbits) {
  if (o == 0) jc_throw_null();
  if (nbits < 0) jc_throw_negarr(-1);
  jc_bitset *b = bitset_of(o);
  b->nwords = nbits == 0 ? 0 : (nbits + 63) / 64;
  b->cap = b->nwords;
  b->bits = b->cap > 0 ? (uint64_t *)GC_MALLOC_ATOMIC(sizeof(uint64_t) * (size_t)b->cap) : NULL;
  if (b->cap > 0) memset(b->bits, 0, sizeof(uint64_t) * (size_t)b->cap);
  return o;
}

static void bitset_check_bit(int32_t bit) {
  if (bit < 0) jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "bit index");
}

static void bitset_check_range(int32_t from, int32_t to) {
  if (from < 0 || to < 0 || from > to) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "bit range");
  }
}

void jc_bitset_set(int64_t o, int32_t bit) {
  bitset_check_bit(bit);
  jc_bitset *b = bitset_of(o);
  int32_t w = bit >> 6;
  bitset_ensure(b, w + 1);
  b->bits[w] |= (uint64_t)1 << (bit & 63);
}

void jc_bitset_set_value(int64_t o, int32_t bit, int32_t value) {
  if (value) jc_bitset_set(o, bit);
  else jc_bitset_clear_bit(o, bit);
}

void jc_bitset_set_range(int64_t o, int32_t from, int32_t to) {
  bitset_check_range(from, to);
  if (from == to) return;
  jc_bitset *b = bitset_of(o);
  bitset_ensure(b, ((to - 1) >> 6) + 1);
  for (int32_t bit = from; bit < to; bit++) b->bits[bit >> 6] |= (uint64_t)1 << (bit & 63);
}

void jc_bitset_set_range_value(int64_t o, int32_t from, int32_t to, int32_t value) {
  if (value) jc_bitset_set_range(o, from, to);
  else jc_bitset_clear_range(o, from, to);
}

void jc_bitset_clear(int64_t o) {
  jc_bitset *b = bitset_of(o);
  if (b->cap > 0 && b->bits != NULL) memset(b->bits, 0, sizeof(uint64_t) * (size_t)b->cap);
  b->nwords = 0;
}

void jc_bitset_clear_bit(int64_t o, int32_t bit) {
  bitset_check_bit(bit);
  jc_bitset *b = bitset_of(o);
  int32_t w = bit >> 6;
  if (w < b->nwords) b->bits[w] &= ~((uint64_t)1 << (bit & 63));
}

void jc_bitset_clear_range(int64_t o, int32_t from, int32_t to) {
  bitset_check_range(from, to);
  jc_bitset *b = bitset_of(o);
  int32_t end = to < b->nwords * 64 ? to : b->nwords * 64;
  for (int32_t bit = from; bit < end; bit++) b->bits[bit >> 6] &= ~((uint64_t)1 << (bit & 63));
}

void jc_bitset_flip(int64_t o, int32_t bit) {
  bitset_check_bit(bit);
  jc_bitset *b = bitset_of(o);
  int32_t w = bit >> 6;
  bitset_ensure(b, w + 1);
  b->bits[w] ^= (uint64_t)1 << (bit & 63);
}

void jc_bitset_flip_range(int64_t o, int32_t from, int32_t to) {
  bitset_check_range(from, to);
  if (from == to) return;
  jc_bitset *b = bitset_of(o);
  bitset_ensure(b, ((to - 1) >> 6) + 1);
  for (int32_t bit = from; bit < to; bit++) b->bits[bit >> 6] ^= (uint64_t)1 << (bit & 63);
}

int32_t jc_bitset_get(int64_t o, int32_t bit) {
  bitset_check_bit(bit);
  jc_bitset *b = bitset_of(o);
  int32_t w = bit >> 6;
  if (w >= b->nwords) return 0;
  return (b->bits[w] >> (bit & 63)) & 1;
}

int64_t jc_bitset_get_range(int64_t o, int32_t from, int32_t to) {
  bitset_check_range(from, to);
  jc_bitset *src = bitset_of(o);
  jc_object *obj = (jc_object *)jc_alloc(jc_class_for_name("java/util/BitSet"));
  jc_bitset_init((int64_t)(intptr_t)obj, to - from);
  jc_bitset *dst = bitset_of((int64_t)(intptr_t)obj);
  for (int32_t bit = from; bit < to; bit++) {
    if (bit < src->nwords * 64 && ((src->bits[bit >> 6] >> (bit & 63)) & 1)) {
      int32_t d = bit - from;
      bitset_ensure(dst, (d >> 6) + 1);
      dst->bits[d >> 6] |= (uint64_t)1 << (d & 63);
    }
  }
  return (int64_t)(intptr_t)obj;
}

int32_t jc_bitset_cardinality(int64_t o) {
  jc_bitset *b = bitset_of(o);
  int32_t n = 0;
  for (int32_t i = 0; i < b->nwords; i++) n += __builtin_popcountll(b->bits[i]);
  return n;
}

int32_t jc_bitset_size(int64_t o) { return bitset_of(o)->cap * 64; }

int32_t jc_bitset_length(int64_t o) {
  jc_bitset *b = bitset_of(o);
  for (int32_t i = b->nwords - 1; i >= 0; i--) {
    if (b->bits[i] != 0) {
      int32_t bit = 64 - __builtin_clzll(b->bits[i]);
      return i * 64 + bit;
    }
  }
  return 0;
}

int32_t jc_bitset_isEmpty(int64_t o) { return jc_bitset_length(o) == 0; }

int32_t jc_bitset_nextSetBit(int64_t o, int32_t from) {
  if (from < 0) jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "fromIndex");
  jc_bitset *b = bitset_of(o);
  int32_t bit = from;
  while (bit < b->nwords * 64) {
    int32_t w = bit >> 6;
    uint64_t word = b->bits[w] >> (bit & 63);
    if (word != 0) return bit + __builtin_ctzll(word);
    bit = (w + 1) * 64;
  }
  return -1;
}

int32_t jc_bitset_nextClearBit(int64_t o, int32_t from) {
  if (from < 0) jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "fromIndex");
  jc_bitset *b = bitset_of(o);
  int32_t bit = from;
  while (bit < b->nwords * 64) {
    int32_t w = bit >> 6;
    uint64_t word = ~(b->bits[w] >> (bit & 63));
    if (word != 0) return bit + __builtin_ctzll(word);
    bit = (w + 1) * 64;
  }
  return bit;
}

int32_t jc_bitset_previousSetBit(int64_t o, int32_t from) {
  if (from < 0) {
    if (from == -1) return -1;
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "fromIndex");
  }
  jc_bitset *b = bitset_of(o);
  int32_t bit = from;
  int32_t maxbit = b->nwords * 64 - 1;
  if (bit > maxbit) bit = maxbit;
  while (bit >= 0) {
    int32_t w = bit >> 6;
    uint64_t word = b->bits[w] & (~(uint64_t)0 >> (63 - (bit & 63)));
    if (word != 0) return w * 64 + (63 - __builtin_clzll(word));
    bit = w * 64 - 1;
  }
  return -1;
}

int32_t jc_bitset_previousClearBit(int64_t o, int32_t from) {
  if (from < 0) {
    if (from == -1) return -1;
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "fromIndex");
  }
  jc_bitset *b = bitset_of(o);
  int32_t bit = from;
  int32_t maxbit = b->nwords * 64 - 1;
  if (bit > maxbit) return bit;
  while (bit >= 0) {
    int32_t w = bit >> 6;
    uint64_t mask = ~(uint64_t)0 >> (63 - (bit & 63));
    uint64_t word = (~b->bits[w]) & mask;
    if (word != 0) return w * 64 + (63 - __builtin_clzll(word));
    bit = w * 64 - 1;
  }
  return -1;
}

int32_t jc_bitset_intersects(int64_t o, int64_t other) {
  jc_bitset *a = bitset_of(o), *b = bitset_of(other);
  int32_t n = a->nwords < b->nwords ? a->nwords : b->nwords;
  for (int32_t i = 0; i < n; i++) if ((a->bits[i] & b->bits[i]) != 0) return 1;
  return 0;
}

void jc_bitset_and(int64_t o, int64_t other) {
  jc_bitset *a = bitset_of(o), *b = bitset_of(other);
  for (int32_t i = 0; i < a->nwords; i++) {
    a->bits[i] = i < b->nwords ? (a->bits[i] & b->bits[i]) : 0;
  }
}

void jc_bitset_or(int64_t o, int64_t other) {
  jc_bitset *a = bitset_of(o), *b = bitset_of(other);
  bitset_ensure(a, b->nwords);
  for (int32_t i = 0; i < b->nwords; i++) a->bits[i] |= b->bits[i];
}

void jc_bitset_xor(int64_t o, int64_t other) {
  jc_bitset *a = bitset_of(o), *b = bitset_of(other);
  bitset_ensure(a, b->nwords);
  for (int32_t i = 0; i < b->nwords; i++) a->bits[i] ^= b->bits[i];
}

void jc_bitset_andNot(int64_t o, int64_t other) {
  jc_bitset *a = bitset_of(o), *b = bitset_of(other);
  int32_t n = a->nwords < b->nwords ? a->nwords : b->nwords;
  for (int32_t i = 0; i < n; i++) a->bits[i] &= ~b->bits[i];
}

static int32_t bitset_effective_words(jc_bitset *b) {
  int32_t n = b->nwords;
  while (n > 0 && b->bits[n - 1] == 0) n--;
  return n;
}

int32_t jc_bitset_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || strcmp(ok->name, "java/util/BitSet") != 0) return 0;
  jc_bitset *a = bitset_of(o), *b = bitset_of(other);
  int32_t an = bitset_effective_words(a), bn = bitset_effective_words(b);
  if (an != bn) return 0;
  for (int32_t i = 0; i < an; i++) if (a->bits[i] != b->bits[i]) return 0;
  return 1;
}

int32_t jc_bitset_hashCode(int64_t o) {
  jc_bitset *b = bitset_of(o);
  int32_t n = bitset_effective_words(b);
  uint64_t h = 1234;
  for (int32_t i = n; --i >= 0;) h ^= b->bits[i] * (uint64_t)(i + 1);
  return (int32_t)((h >> 32) ^ h);
}

int64_t jc_bitset_toString(int64_t o) {
  jc_bitset *b = bitset_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  int32_t written = 0;
  for (int32_t i = 0; i < b->nwords; i++) {
    uint64_t word = b->bits[i];
    while (word != 0) {
      int32_t tz = __builtin_ctzll(word);
      if (written++ > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
      jc_sb_append_int(sb, i * 64 + tz);
      word &= word - 1;
    }
  }
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}

int64_t jc_bitset_toLongArray(int64_t o) {
  jc_bitset *b = bitset_of(o);
  int32_t n = bitset_effective_words(b);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[J"), n, 8);
  int64_t *data = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) data[i] = (int64_t)b->bits[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_bitset_toByteArray(int64_t o) {
  jc_bitset *b = bitset_of(o);
  int32_t n = bitset_effective_words(b);
  int32_t bytes = n * 8;
  while (bytes > 0) {
    uint8_t v = (uint8_t)((b->bits[(bytes - 1) >> 3] >> (((bytes - 1) & 7) * 8)) & 0xFF);
    if (v != 0) break;
    bytes--;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), bytes, 1);
  uint8_t *data = (uint8_t *)a->data;
  for (int32_t i = 0; i < bytes; i++) {
    data[i] = (uint8_t)((b->bits[i >> 3] >> ((i & 7) * 8)) & 0xFF);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_bitset_valueOf_long(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *src = (int64_t *)a->data;
  int32_t n = a->length;
  while (n > 0 && src[n - 1] == 0) n--;
  int64_t obj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/BitSet"));
  jc_bitset_init(obj, n * 64);
  jc_bitset *b = bitset_of(obj);
  for (int32_t i = 0; i < n; i++) b->bits[i] = (uint64_t)src[i];
  return obj;
}

int64_t jc_bitset_valueOf_byte(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  uint8_t *src = (uint8_t *)a->data;
  int32_t n = a->length;
  while (n > 0 && src[n - 1] == 0) n--;
  int32_t words = (n + 7) / 8;
  int64_t obj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/BitSet"));
  jc_bitset_init(obj, words * 64);
  jc_bitset *b = bitset_of(obj);
  for (int32_t i = 0; i < n; i++) {
    b->bits[i >> 3] |= ((uint64_t)src[i]) << ((i & 7) * 8);
  }
  return obj;
}

int64_t jc_bitset_clone(int64_t o) {
  jc_bitset *src = bitset_of(o);
  jc_class *k = jc_class_of(o);
  if (k == NULL) k = jc_class_for_name("java/util/BitSet");
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  if (k->size > 0) memcpy((void *)(intptr_t)obj, (void *)(intptr_t)o, (size_t)k->size);
  jc_bitset *dst = bitset_of(obj);
  dst->cap = src->cap;
  dst->nwords = src->nwords;
  dst->bits = NULL;
  if (src->cap > 0 && src->bits != NULL) {
    dst->bits = (uint64_t *)GC_MALLOC_ATOMIC(sizeof(uint64_t) * (size_t)src->cap);
    memcpy(dst->bits, src->bits, sizeof(uint64_t) * (size_t)src->cap);
  }
  return obj;
}

int64_t jc_bitset_stream(int64_t o) {
  jc_bitset *b = bitset_of(o);
  int64_t list = new_list_obj();
  for (int32_t i = 0; i < b->nwords; i++) {
    uint64_t word = b->bits[i];
    while (word != 0) {
      int32_t tz = __builtin_ctzll(word);
      jc_list_add(list, jc_box(g_integer, i * 64 + tz));
      word &= word - 1;
    }
  }
  return jc_stream_new(list, 1);
}

static jc_class *enum_declaring_class_of(int64_t key) {
  if (key == 0) return NULL;
  jc_class *k = jc_class_of(key);
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->super != NULL && c->super->name != NULL &&
        strcmp(c->super->name, "java/lang/Enum") == 0) return c;
  }
  return k;
}

int64_t jc_enummap_init_class(int64_t o, int64_t cls) {
  if (o == 0 || cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  jc_ensure_class(k);
  map_reset((jc_map *)(intptr_t)o, JC_MAP_ENUM_ORDER);
  ((jc_map *)(intptr_t)o)->aux = cls;
  return o;
}

static int64_t enummap_copy_from(int64_t o, int64_t other, jc_class *keyClass) {
  map_reset((jc_map *)(intptr_t)o, JC_MAP_ENUM_ORDER);
  ((jc_map *)(intptr_t)o)->aux = (int64_t)(intptr_t)keyClass;
  int64_t keys = jc_map_keySet(other);
  int64_t it = jc_set_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    jc_map_put(o, k, jc_map_get(other, k));
  }
  return o;
}

int64_t jc_enummap_init_copy(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  jc_class *oc = jc_class_of(other);
  jc_class *kc = NULL;
  if (oc != NULL && strcmp(oc->name, "java/util/EnumMap") == 0) {
    kc = (jc_class *)(intptr_t)((jc_map *)(intptr_t)other)->aux;
  }
  if (kc == NULL) {
    int64_t keys = jc_map_keySet(other);
    int64_t it = jc_set_iterator(keys);
    if (jc_iter_hasNext(it)) kc = enum_declaring_class_of(jc_iter_next(it));
  }
  return enummap_copy_from(o, other, kc);
}

int64_t jc_enummap_init_map(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  jc_class *oc = jc_class_of(other);
  if (oc != NULL && strcmp(oc->name, "java/util/EnumMap") == 0) {
    return jc_enummap_init_copy(o, other);
  }
  if (jc_map_size(other) == 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Specified map is empty");
  }
  int64_t keys = jc_map_keySet(other);
  int64_t it = jc_set_iterator(keys);
  int64_t first = jc_iter_next(it);
  jc_class *kc = enum_declaring_class_of(first);
  return enummap_copy_from(o, other, kc);
}

static int64_t enumset_new(jc_class *keyClass) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/EnumSet"));
  jc_object *m = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)m);
  ((jc_map *)(intptr_t)m)->flags = JC_MAP_ENUM_ORDER;
  ((jc_map *)(intptr_t)m)->aux = (int64_t)(intptr_t)keyClass;
  jc_iter *it = (jc_iter *)GC_MALLOC(sizeof(jc_iter));
  it->kind = 1;
  it->idx = 0;
  it->owner = (int64_t)(intptr_t)m;
  *(jc_iter **)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

static jc_class *enumset_key_class(int64_t s) {
  if (s == 0) return NULL;
  jc_iter *it = *(jc_iter **)((char *)(intptr_t)s + 8);
  if (it == NULL) return NULL;
  jc_map *m = (jc_map *)(intptr_t)it->owner;
  return (jc_class *)(intptr_t)m->aux;
}

int64_t jc_enumset_type(int64_t o) {
  return (int64_t)(intptr_t)enumset_key_class(o);
}

static int64_t enumset_for_class(jc_class *kc) {
  if (kc == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not an enum class");
  }
  jc_ensure_class(kc);
  return enumset_new(kc);
}

int64_t jc_enumset_noneOf(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return enumset_for_class((jc_class *)(intptr_t)cls);
}

int64_t jc_enumset_allOf(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  jc_ensure_class(k);
  int32_t n = jc_reflect_enum_constants(k, NULL, 0);
  int64_t *vals = n > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n) : NULL;
  if (n > 0) jc_reflect_enum_constants(k, vals, n);
  int64_t set = enumset_new(k);
  for (int32_t i = 0; i < n; i++) jc_set_add(set, vals[i]);
  return set;
}

static int64_t enumset_from_keys(int64_t *keys, int32_t n) {
  if (n <= 0 || keys[0] == 0) jc_throw_null();
  jc_class *kc = enum_declaring_class_of(keys[0]);
  int64_t set = enumset_new(kc);
  for (int32_t i = 0; i < n; i++) jc_set_add(set, keys[i]);
  return set;
}

int64_t jc_enumset_of_1(int64_t e1) { return enumset_from_keys(&e1, 1); }
int64_t jc_enumset_of_2(int64_t e1, int64_t e2) {
  int64_t keys[2] = {e1, e2}; return enumset_from_keys(keys, 2);
}
int64_t jc_enumset_of_3(int64_t e1, int64_t e2, int64_t e3) {
  int64_t keys[3] = {e1, e2, e3}; return enumset_from_keys(keys, 3);
}
int64_t jc_enumset_of_4(int64_t e1, int64_t e2, int64_t e3, int64_t e4) {
  int64_t keys[4] = {e1, e2, e3, e4}; return enumset_from_keys(keys, 4);
}
int64_t jc_enumset_of_5(int64_t e1, int64_t e2, int64_t e3, int64_t e4, int64_t e5) {
  int64_t keys[5] = {e1, e2, e3, e4, e5}; return enumset_from_keys(keys, 5);
}

int64_t jc_enumset_of_varargs(int64_t first, int64_t rest) {
  if (first == 0) jc_throw_null();
  jc_class *kc = enum_declaring_class_of(first);
  int64_t set = enumset_new(kc);
  jc_set_add(set, first);
  if (rest == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)rest;
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) jc_set_add(set, slots[i]);
  return set;
}

int64_t jc_enumset_copyOf_set(int64_t other) {
  if (other == 0) jc_throw_null();
  jc_class *kc = enumset_key_class(other);
  if (kc == NULL) return jc_enumset_copyOf_coll(other);
  int64_t set = enumset_new(kc);
  int64_t it = jc_coll_iterator(other);
  while (jc_iter_hasNext(it)) jc_set_add(set, jc_iter_next(it));
  return set;
}

int64_t jc_enumset_copyOf_coll(int64_t other) {
  if (other == 0) jc_throw_null();
  jc_class *oc = jc_class_of(other);
  if (oc != NULL && strcmp(oc->name, "java/util/EnumSet") == 0) return jc_enumset_copyOf_set(other);
  if (jc_coll_size(other) == 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Collection is empty");
  }
  int64_t it = jc_coll_iterator(other);
  int64_t first = jc_iter_next(it);
  if (first == 0) jc_throw_null();
  jc_class *kc = enum_declaring_class_of(first);
  int64_t set = enumset_new(kc);
  jc_set_add(set, first);
  while (jc_iter_hasNext(it)) jc_set_add(set, jc_iter_next(it));
  return set;
}

int64_t jc_enumset_clone(int64_t o) {
  return jc_enumset_copyOf_set(o);
}

int64_t jc_enumset_complementOf(int64_t other) {
  if (other == 0) jc_throw_null();
  jc_class *kc = enumset_key_class(other);
  if (kc == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not an EnumSet");
  }
  jc_ensure_class(kc);
  int32_t n = jc_reflect_enum_constants(kc, NULL, 0);
  int64_t *vals = n > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n) : NULL;
  if (n > 0) jc_reflect_enum_constants(kc, vals, n);
  int64_t set = enumset_new(kc);
  for (int32_t i = 0; i < n; i++) {
    if (!jc_set_contains(other, vals[i])) jc_set_add(set, vals[i]);
  }
  return set;
}

int64_t jc_enumset_range(int64_t from, int64_t to) {
  if (from == 0 || to == 0) jc_throw_null();
  jc_class *kf = enum_declaring_class_of(from);
  jc_class *kt = enum_declaring_class_of(to);
  if (kf != kt) jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "different enum types");
  int32_t lo = jc_enum_ordinal(from), hi = jc_enum_ordinal(to);
  if (lo > hi) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "from > to");
  jc_ensure_class(kf);
  int32_t n = jc_reflect_enum_constants(kf, NULL, 0);
  int64_t *vals = n > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n) : NULL;
  if (n > 0) jc_reflect_enum_constants(kf, vals, n);
  int64_t set = enumset_new(kf);
  for (int32_t i = 0; i < n; i++) {
    int32_t o = jc_enum_ordinal(vals[i]);
    if (o >= lo && o <= hi) jc_set_add(set, vals[i]);
  }
  return set;
}

/* ------------------------------- W4 interface-typed collection dispatch */

/* coll_kind lets Collection/Set/Queue call sites reach the right native
 * container when the variable is typed as an interface. */
static int32_t coll_kind(int64_t o) {
  if (o == 0) jc_throw_null();
  const char *n = jc_class_of(o)->name;
  if (strcmp(n, "java/util/Set") == 0 || strcmp(n, "java/util/HashSet") == 0 ||
      strcmp(n, "java/util/LinkedHashSet") == 0 || strcmp(n, "java/util/EnumSet") == 0 ||
      strcmp(n, "java/util/concurrent/CopyOnWriteArraySet") == 0 ||
      strcmp(n, "java/util/concurrent/ConcurrentSkipListSet") == 0) return 1;
  if (strcmp(n, "java/util/TreeSet") == 0) return 2;
  if (strcmp(n, "java/util/PriorityQueue") == 0) return 3;
  if (strcmp(n, "java/util/concurrent/LinkedTransferQueue") == 0) return 4;
  if (strcmp(n, "java/util/concurrent/DelayQueue") == 0) return 5;
  return 0;
}

static void *coll_compiled_dispatch(int64_t o, const char *m, const char *d) {
  if (o == 0) return NULL;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->vtable_len <= 0) return NULL;
  static const char *ifaces[] = {
    "java/util/Queue", "java/util/concurrent/BlockingQueue",
    "java/util/List", "java/util/Set", "java/util/Collection",
    "java/lang/Iterable", NULL
  };
  for (int i = 0; ifaces[i] != NULL; i++) {
    jc_class *ic = jc_class_for_name(ifaces[i]);
    if (ic == NULL) continue;
    void *fn = jc_itab_lookup_opt(k, ic, m, d);
    if (fn != NULL) return fn;
  }
  return NULL;
}

int32_t jc_coll_size(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_coll_size(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "size", "()I"); if (fn) { int64_t r = ((int64_t (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return (int32_t)r; } }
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
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_coll_isEmpty(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "isEmpty", "()Z"); if (fn) { int64_t r = ((int64_t (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return (int32_t)r; } }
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
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_coll_add(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "add", "(Ljava/lang/Object;)Z"); if (fn) { int64_t r = ((int64_t (*)(int64_t, int64_t))fn)(o, v); if (locked) wrapper_exit(o); return (int32_t)r; } }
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
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_coll_contains(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "contains", "(Ljava/lang/Object;)Z"); if (fn) { int64_t r = ((int64_t (*)(int64_t, int64_t))fn)(o, v); if (locked) wrapper_exit(o); return (int32_t)r; } }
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
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_coll_remove_obj(target, v);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "remove", "(Ljava/lang/Object;)Z"); if (fn) { int64_t r = ((int64_t (*)(int64_t, int64_t))fn)(o, v); if (locked) wrapper_exit(o); return (int32_t)r; } }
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
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    jc_coll_clear(target);
    if (locked) wrapper_exit(o);
    return;
  }
  { void *fn = coll_compiled_dispatch(o, "clear", "()V"); if (fn) { ((void (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return; } }
  switch (coll_kind(o)) {
    case 1: jc_set_clear(o); return;
    case 2: jc_map_clear(treeset_map(o)); return;
    case 3: jc_pq_clear(o); return;
    case 4: jc_ltq_clear(o); return;
    case 5: jc_delay_clear(o); return;
  }
  jc_list_clear(o);
}

int64_t jc_coll_iterator(int64_t o) {
  int32_t unmod = wrapper_is_unmod(wrapper_kind(o));
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_coll_iterator(target);
    if (unmod) {
      jc_iter *it = *(jc_iter **)((char *)(intptr_t)r + 8);
      if (it != NULL) it->unmod = 1;
    }
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t r;
  switch (coll_kind(o)) {
    case 1: r = jc_set_iterator(o); break;
    case 2: r = jc_treeset_iterator(o); break;
    case 3: r = jc_pq_iterator(o); break;
    case 4: r = jc_ltq_iterator(o); break;
    case 5: r = jc_delay_iterator(o); break;
    default: r = jc_list_iterator(o); break;
  }
  if (locked) wrapper_exit(o);
  return r;
}

int64_t jc_coll_to_array(int64_t o, int64_t arr) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_coll_to_array(target, arr);
    if (locked) wrapper_exit(o);
    return r;
  }
  int32_t k = coll_kind(o);
  if (k != 0) {
    int64_t list = new_list_obj();
    if (k == 3) {
      for (int32_t i = 0; i < jc_pq_size(o); i++) jc_list_add(list, ((jc_list *)(intptr_t)o)->elems[i]);
    } else {
      int64_t it = jc_coll_iterator(o);
      while (jc_iter_hasNext(it)) jc_list_add(list, jc_iter_next(it));
    }
    int64_t r = jc_list_to_array(list, arr);
    if (locked) wrapper_exit(o);
    return r;
  }
  int64_t r = jc_list_to_array(o, arr);
  if (locked) wrapper_exit(o);
  return r;
}
int64_t jc_coll_to_string(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_coll_to_string(target);
    if (locked) wrapper_exit(o);
    return r;
  }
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
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_coll_peek(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "peek", "()Ljava/lang/Object;"); if (fn) { int64_t r = ((int64_t (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return r; } }
  int32_t k = coll_kind(o);
  if (k == 3) return jc_pq_peek(o);
  if (k == 4) return jc_ltq_peek(o);
  if (k == 5) return jc_delay_peek(o);
  return jc_list_peek_first(o);
}

int64_t jc_coll_poll(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int64_t r = jc_coll_poll(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "poll", "()Ljava/lang/Object;"); if (fn) { int64_t r = ((int64_t (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return r; } }
  int32_t k = coll_kind(o);
  if (k == 3) return jc_pq_poll(o);
  if (k == 4) return jc_ltq_poll(o);
  if (k == 5) return jc_delay_poll(o);
  return jc_list_poll(o);
}

int64_t jc_coll_element(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_coll_element(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "element", "()Ljava/lang/Object;"); if (fn) { int64_t r = ((int64_t (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return r; } }
  if (coll_kind(o) == 4) {
    int64_t v = jc_ltq_peek(o);
    if (v == 0) {
      if (locked) wrapper_exit(o);
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  if (coll_kind(o) == 5) {
    int64_t v = jc_delay_peek(o);
    if (v == 0) {
      if (locked) wrapper_exit(o);
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  if (coll_kind(o) == 3) {
    int64_t v = jc_pq_peek(o);
    if (v == 0) {
      if (locked) wrapper_exit(o);
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  return jc_list_get_first(o);
}

int64_t jc_coll_remove_head(int64_t o) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int64_t r = jc_coll_remove_head(target);
    if (locked) wrapper_exit(o);
    return r;
  }
  { void *fn = coll_compiled_dispatch(o, "remove", "()Ljava/lang/Object;"); if (fn) { int64_t r = ((int64_t (*)(int64_t))fn)(o); if (locked) wrapper_exit(o); return r; } }
  if (coll_kind(o) == 4) {
    int64_t v = jc_ltq_poll(o);
    if (v == 0) {
      if (locked) wrapper_exit(o);
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  if (coll_kind(o) == 5) {
    int64_t v = jc_delay_poll(o);
    if (v == 0) {
      if (locked) wrapper_exit(o);
      jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "queue is empty");
    }
    return v;
  }
  if (coll_kind(o) == 3) {
    int64_t v = jc_pq_poll(o);
    if (v == 0) {
      if (locked) wrapper_exit(o);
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
  jc_cow_list_init(list);
  *(int64_t *)((char *)(intptr_t)o + 8) = list;
  if (coll != 0) {
    jc_list *src = (jc_list *)(intptr_t)coll_to_list(coll);
    for (int32_t i = 0; i < src->size; i++) jc_cow_list_add_if_absent(list, src->elems[i]);
  }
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

static int32_t skipmap_is_desc_class(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL ||
      strcmp(k->name, "java/util/concurrent/ConcurrentSkipListMap") != 0) return 0;
  return ((jc_treemap *)(intptr_t)o)->desc ? 1 : 0;
}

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
  return jc_tree_comparator(o);
}

int64_t jc_skipmap_firstKey(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  if (t->size == 0) {
    pthread_mutex_unlock(&g_skip_lock);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "map is empty");
  }
  int64_t k = t->desc ? t->keys[t->size - 1] : t->keys[0];
  pthread_mutex_unlock(&g_skip_lock);
  return k;
}

int64_t jc_skipmap_lastKey(int64_t o) {
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  if (t->size == 0) {
    pthread_mutex_unlock(&g_skip_lock);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "map is empty");
  }
  int64_t k = t->desc ? t->keys[0] : t->keys[t->size - 1];
  pthread_mutex_unlock(&g_skip_lock);
  return k;
}

static int64_t skipmap_find_key_locked(jc_treemap *t, int64_t k, int32_t mode) {
  /* mode: 0 ceiling >=, 1 floor <=, 2 higher >, 3 lower < */
  jc_treemap *r = tree_root(t);
  int64_t result = 0;
  for (int32_t i = 0; i < r->size; i++) {
    int64_t key = r->keys[i];
    if (t->root != 0 && !tree_key_in_range(t, key)) continue;
    int32_t c = tree_compare(r, key, k);
    if (mode == 0 && c >= 0) return key;
    if (mode == 2 && c > 0) return key;
    if ((mode == 1 && c <= 0) || (mode == 3 && c < 0)) result = key;
  }
  return result;
}

int64_t jc_skipmap_ceilingKey(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_skipmap_ceilingKey(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 0);
  pthread_mutex_unlock(&g_skip_lock);
  if (locked) wrapper_exit(o);
  return r;
}
int64_t jc_skipmap_floorKey(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_skipmap_floorKey(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 1);
  pthread_mutex_unlock(&g_skip_lock);
  if (locked) wrapper_exit(o);
  return r;
}
int64_t jc_skipmap_higherKey(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_skipmap_higherKey(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 2);
  pthread_mutex_unlock(&g_skip_lock);
  if (locked) wrapper_exit(o);
  return r;
}
int64_t jc_skipmap_lowerKey(int64_t o, int64_t k) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int64_t r = jc_skipmap_lowerKey(target, k);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (o == 0) jc_throw_null();
  pthread_mutex_lock(&g_skip_lock);
  int64_t r = skipmap_find_key_locked((jc_treemap *)(intptr_t)o, k, 3);
  pthread_mutex_unlock(&g_skip_lock);
  if (locked) wrapper_exit(o);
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
  int32_t at = t->desc ? t->size - 1 : 0;
  int64_t r = t->size > 0 ? skipmap_make_entry(0, t->keys[at], t->vals[at]) : 0;
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_lastEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int32_t at = t->desc ? 0 : t->size - 1;
  int64_t r = t->size > 0 ? skipmap_make_entry(0, t->keys[at], t->vals[at]) : 0;
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_pollFirstEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int64_t r = 0;
  if (t->size > 0) {
    int32_t at = t->desc ? t->size - 1 : 0;
    int64_t k = t->keys[at];
    r = skipmap_make_entry(0, k, t->vals[at]);
    jc_tree_remove(o, k);
  }
  pthread_mutex_unlock(&g_skip_lock);
  return r;
}

int64_t jc_skipmap_pollLastEntry(int64_t o) {
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)o;
  int64_t r = 0;
  if (t->size > 0) {
    int32_t at = t->desc ? 0 : t->size - 1;
    int64_t k = t->keys[at];
    r = skipmap_make_entry(0, k, t->vals[at]);
    jc_tree_remove(o, k);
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
  for (int32_t i = 0; i < t->size; i++) {
    int32_t at = t->desc ? t->size - 1 - i : i;
    jc_list_add(list, t->vals[at]);
  }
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
  int32_t desc = t->desc;
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < n; i++) {
    int32_t at = desc ? n - 1 - i : i;
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, ks[at]);
    jc_sb_append_char(sb, '=');
    jc_sb_append_obj(sb, vs[at]);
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
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  if (t->size == 0) {
    pthread_mutex_unlock(&g_skip_lock);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "set is empty");
  }
  int64_t v = t->keys[0];
  pthread_mutex_unlock(&g_skip_lock);
  return v;
}
int64_t jc_skipset_last(int64_t o) {
  int64_t m = skipset_map(o);
  pthread_mutex_lock(&g_skip_lock);
  jc_treemap *t = (jc_treemap *)(intptr_t)m;
  if (t->size == 0) {
    pthread_mutex_unlock(&g_skip_lock);
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "set is empty");
  }
  int64_t v = t->keys[t->size - 1];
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

int32_t jc_coll_addAll(int64_t o, int64_t other) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_coll_addAll(target, other);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (other == 0) jc_throw_null();
  switch (coll_kind(o)) {
    case 1: return jc_set_addAll(o, other);
    case 2: {
      jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
      int32_t changed = 0;
      for (int32_t i = 0; i < l->size; i++) if (jc_treeset_add(o, l->elems[i])) changed = 1;
      return changed;
    }
    case 3: {
      jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
      int32_t changed = 0;
      for (int32_t i = 0; i < l->size; i++) if (jc_pq_add(o, l->elems[i])) changed = 1;
      return changed;
    }
  }
  return jc_list_addAll(o, other);
}

int32_t jc_coll_containsAll(int64_t o, int64_t other) {
  int64_t target; int32_t locked = wrapper_enter(o, 0, &target);
  if (target != o) {
    int32_t r = jc_coll_containsAll(target, other);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (other == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
  for (int32_t i = 0; i < l->size; i++) {
    if (!jc_coll_contains(o, l->elems[i])) return 0;
  }
  return 1;
}

int32_t jc_coll_removeAll(int64_t o, int64_t other) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_coll_removeAll(target, other);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (other == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)coll_to_list(other);
  int32_t changed = 0;
  for (int32_t i = 0; i < l->size; i++) {
    if (jc_coll_remove_obj(o, l->elems[i])) changed = 1;
  }
  return changed;
}

int32_t jc_coll_retainAll(int64_t o, int64_t other) {
  int64_t target; int32_t locked = wrapper_enter(o, 1, &target);
  if (target != o) {
    int32_t r = jc_coll_retainAll(target, other);
    if (locked) wrapper_exit(o);
    return r;
  }
  if (other == 0) jc_throw_null();
  jc_list *keep = (jc_list *)(intptr_t)coll_to_list(other);
  int32_t changed = 0;
  int64_t it = jc_coll_iterator(o);
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    int32_t found = 0;
    for (int32_t i = 0; i < keep->size; i++) {
      if (key_equals(v, keep->elems[i])) { found = 1; break; }
    }
    if (!found) { jc_coll_remove_obj(o, v); changed = 1; }
  }
  return changed;
}
