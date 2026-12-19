/* JVMTI 1.2 native agent interface, event hooks and debug method registry. */
#include "jc.h"
#include "jc_jni.h"
#include "jc_debug.h"
#include "jc_jvmti.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern JNIEnv *jc_jni_current_env(void);
extern JavaVM *jc_jni_vm(void);
extern int64_t jc_instrument_get_object_size(int64_t self, int64_t obj);
extern int32_t jc_jdwp_method_entry(jc_class *k, const char *name, const char *desc,
                                    int64_t *locals, int32_t max_locals);
extern int32_t jc_jdwp_method_exit(jc_class *k, const char *name, const char *desc);
extern void jc_jdwp_start(const char *options);

typedef struct JvmtiBreakpoint {
  JvmtiMethod *method;
  jlocation loc;
  struct JvmtiBreakpoint *next;
} JvmtiBreakpoint;

typedef struct JvmtiRawMonitor {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  char *name;
  int32_t magic;
  struct JvmtiRawMonitor *next;
} JvmtiRawMonitor;

typedef struct JvmtiState {
  const struct jvmtiInterface_1_ *functions; /* must be first */
  uint32_t magic;
  void *local_storage;
  jvmtiEventCallbacks callbacks;
  jvmtiCapabilities caps;
  unsigned char enabled[129];
  int32_t callbacks_set;
  int32_t disposed;
  struct JvmtiState *next;
} JvmtiState;

#define JVMTI_STATE_MAGIC 0x4a564d54u

static void *g_jvmti_funcs[156];
static JvmtiState g_bootstrap_state;
static JvmtiState *g_states;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static volatile int32_t g_active;
static JC_THREAD_LOCAL JvmtiState *tls_state;
static JvmtiMethod *g_methods;
static JvmtiField *g_fields;
static JvmtiBreakpoint *g_breakpoints;
static JvmtiRawMonitor *g_monitors;
static const jc_debug_class_entry *g_debug_classes;
static int32_t g_debug_class_count;
static const jc_debug_method_entry *g_debug_methods;
static int32_t g_debug_method_count;

void jc_register_debug_info(const jc_debug_class_entry *classes, int32_t class_count,
                            const jc_debug_method_entry *methods, int32_t method_count) {
  g_debug_classes = classes;
  g_debug_class_count = class_count > 0 ? class_count : 0;
  g_debug_methods = methods;
  g_debug_method_count = method_count > 0 ? method_count : 0;
}

static const jc_debug_method_entry *jv_debug_aot_method(jc_class *cls,
                                                        const char *name,
                                                        const char *desc) {
  for (int32_t i = 0; i < g_debug_method_count; i++) {
    const jc_debug_method_entry *m = &g_debug_methods[i];
    if (m->cls == cls && m->name != NULL && m->desc != NULL &&
        strcmp(m->name, name) == 0 && strcmp(m->desc, desc) == 0)
      return m;
  }
  return NULL;
}

const char *jc_debug_source_file(jc_class *k) {
  const char *src = jc_dynamic_source_file(k);
  if (src != NULL) return src;
  for (int32_t i = 0; i < g_debug_class_count; i++) {
    if (g_debug_classes[i].cls == k) return g_debug_classes[i].source_file;
  }
  return NULL;
}

typedef struct JvmtiFrameCtx {
  jc_class *cls;
  const char *name;
  const char *desc;
  jint pc;
  int64_t *locals;
  int32_t max_locals;
  jint depth;
  struct JvmtiFrameCtx *prev;
} JvmtiFrameCtx;
static JC_THREAD_LOCAL JvmtiFrameCtx *tls_ctx;

static jvmtiError JNICALL jvmti_stub(void) { return JVMTI_ERROR_NOT_AVAILABLE; }

static char *jv_dup(const char *s) {
  if (s == NULL) s = "";
  size_t n = strlen(s);
  char *o = (char *)GC_MALLOC(n + 1);
  if (o != NULL) memcpy(o, s, n + 1);
  return o;
}

static char *jv_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  if (out == NULL) return NULL;
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) {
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

static int64_t jv_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static JvmtiState *jv_state(jvmtiEnv *env) {
  JvmtiState *st = (JvmtiState *)(void *)env;
  if (st == NULL || st->magic != JVMTI_STATE_MAGIC) return NULL;
  return st;
}

static int jv_alloc(JvmtiState *st, size_t n, unsigned char **out) {
  (void)st;
  if (out == NULL) return JVMTI_ERROR_NULL_POINTER;
  unsigned char *p = (unsigned char *)GC_MALLOC(n > 0 ? n : 1);
  if (p == NULL) return JVMTI_ERROR_OUT_OF_MEMORY;
  memset(p, 0, n > 0 ? n : 1);
  *out = p;
  return JVMTI_ERROR_NONE;
}

static char *jv_str_alloc(JvmtiState *st, const char *s) {
  char *out = NULL;
  if (jv_alloc(st, (s ? strlen(s) : 0) + 1, (unsigned char **)&out) != JVMTI_ERROR_NONE)
    return NULL;
  if (s != NULL) strcpy(out, s);
  return out;
}

static void jv_update_active(void) {
  int32_t active = 0;
  pthread_mutex_lock(&g_mu);
  if (g_breakpoints != NULL) active = 1;
  for (JvmtiState *s = &g_bootstrap_state; s != NULL && !active; s = s->next) {
    if (!s->callbacks_set) continue;
    for (int i = 50; i <= 88; i++) {
      if (s->enabled[i]) { active = 1; break; }
    }
  }
  pthread_mutex_unlock(&g_mu);
  if (active) __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);
  else __atomic_store_n(&g_active, 0, __ATOMIC_RELEASE);
}

void jc_jvmti_mark_active(void) { __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE); }

int32_t jc_jvmti_active(void) {
  return __atomic_load_n(&g_active, __ATOMIC_ACQUIRE);
}

/* ------------------------------------------------------------- registry */

static const char *jv_class_signature(jc_class *k, char *buf, size_t cap) {
  if (k == NULL || k->name == NULL) { buf[0] = 0; return buf; }
  if (k->kind == JC_KIND_ARRAY) {
    snprintf(buf, cap, "%s", k->name);
    return buf;
  }
  if (k->kind == JC_KIND_PRIMITIVE || k->name[0] != 0 && strchr(k->name, '/') == NULL &&
      (strcmp(k->name, "int") == 0 || strcmp(k->name, "long") == 0 ||
       strcmp(k->name, "byte") == 0 || strcmp(k->name, "short") == 0 ||
       strcmp(k->name, "char") == 0 || strcmp(k->name, "boolean") == 0 ||
       strcmp(k->name, "float") == 0 || strcmp(k->name, "double") == 0 ||
       strcmp(k->name, "void") == 0)) {
    const char *p = k->name;
    char c = 'L';
    if (!strcmp(p, "int")) c = 'I';
    else if (!strcmp(p, "long")) c = 'J';
    else if (!strcmp(p, "byte")) c = 'B';
    else if (!strcmp(p, "short")) c = 'S';
    else if (!strcmp(p, "char")) c = 'C';
    else if (!strcmp(p, "boolean")) c = 'Z';
    else if (!strcmp(p, "float")) c = 'F';
    else if (!strcmp(p, "double")) c = 'D';
    else if (!strcmp(p, "void")) c = 'V';
    snprintf(buf, cap, "%c", c);
    return buf;
  }
  snprintf(buf, cap, "L%s;", k->name);
  return buf;
}

static int32_t jv_arg_slots(const char *desc) {
  if (desc == NULL || desc[0] != '(') return 0;
  const char *p = desc + 1;
  int32_t slots = 0;
  while (*p && *p != ')') {
    if (*p == '[') {
      while (*p == '[') p++;
      if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; }
      else if (*p) p++;
      slots++;
    } else if (*p == 'L') {
      while (*p && *p != ';') p++;
      if (*p == ';') p++;
      slots++;
    } else {
      slots += (*p == 'J' || *p == 'D') ? 2 : 1;
      p++;
    }
  }
  return slots;
}

static JvmtiMethod *jv_find_method_locked(jc_class *cls, const char *name, const char *desc) {
  for (JvmtiMethod *m = g_methods; m != NULL; m = m->next) {
    if (m->cls == cls && m->name != NULL && m->desc != NULL &&
        strcmp(m->name, name) == 0 && strcmp(m->desc, desc) == 0 && !m->obsolete)
      return m;
  }
  return NULL;
}

static JvmtiMethod *jv_method_get(jc_class *cls, const char *name, const char *desc) {
  if (cls == NULL || name == NULL || desc == NULL) return NULL;
  pthread_mutex_lock(&g_mu);
  JvmtiMethod *m = jv_find_method_locked(cls, name, desc);
  pthread_mutex_unlock(&g_mu);
  if (m != NULL) return m;
  const jc_reflect_class *rc = jc_reflect_meta_for(cls);
  const jc_reflect_method *rm = NULL;
  if (rc != NULL) {
    for (int32_t i = 0; i < rc->mcount; i++) {
      const jc_reflect_method *c = &rc->methods[i];
      if (strcmp(c->name, name) == 0 && strcmp(c->desc, desc) == 0) { rm = c; break; }
    }
  }
  int32_t dyn = 0;
  const uint8_t *code = NULL, *orig = NULL;
  int32_t code_len = 0, max_locals = 0, max_stack = 0, access = rm ? rm->access : 0;
  int32_t orig_len = 0, line_count = 0, local_count = 0;
  const int32_t *line_bci = NULL, *line_num = NULL, *ls = NULL, *ll = NULL, *lsl = NULL;
  const char **ln = NULL, **ld = NULL;
  if (jc_dynamic_method_debug(cls, name, desc, &code, &code_len, &max_locals, &max_stack,
                              &access, &orig, &orig_len, &line_bci, &line_num, &line_count,
                              &ls, &ll, &lsl, &ln, &ld, &local_count)) {
    dyn = 1;
  } else {
    const jc_debug_method_entry *dm = jv_debug_aot_method(cls, name, desc);
    if (dm != NULL) {
      code = dm->code;
      code_len = dm->code_len;
      max_locals = dm->max_locals;
      max_stack = dm->max_stack;
      access = dm->access;
      if (dm->lines != NULL && dm->line_count > 0) {
        int32_t *bci = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)dm->line_count);
        int32_t *num = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)dm->line_count);
        for (int32_t i = 0; i < dm->line_count; i++) {
          bci[i] = dm->lines[i].bci;
          num[i] = dm->lines[i].line;
        }
        line_bci = bci;
        line_num = num;
        line_count = dm->line_count;
      }
      if (dm->locals != NULL && dm->local_count > 0) {
        int32_t n = dm->local_count;
        int32_t *starts = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        int32_t *lens = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        int32_t *slots = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        const char **names = (const char **)GC_MALLOC(sizeof(char *) * (size_t)n);
        const char **descs = (const char **)GC_MALLOC(sizeof(char *) * (size_t)n);
        for (int32_t i = 0; i < n; i++) {
          starts[i] = dm->locals[i].start;
          lens[i] = dm->locals[i].len;
          slots[i] = dm->locals[i].slot;
          names[i] = dm->locals[i].name;
          descs[i] = dm->locals[i].desc;
        }
        ls = starts;
        ll = lens;
        lsl = slots;
        ln = names;
        ld = descs;
        local_count = n;
      }
    } else if (rm == NULL) {
      return NULL;
    }
  }
  m = (JvmtiMethod *)GC_MALLOC(sizeof(JvmtiMethod));
  memset(m, 0, sizeof *m);
  m->cls = cls;
  m->name = jv_dup(name);
  m->desc = jv_dup(desc);
  m->access = access;
  m->is_dynamic = dyn;
  m->code = code;
  m->code_len = code_len;
  m->max_locals = max_locals;
  m->arg_slots = jv_arg_slots(desc) + ((access & 0x0008) ? 0 : 1);
  m->orig = orig;
  m->orig_len = orig_len;
  m->line_bci = line_bci;
  m->line_num = line_num;
  m->line_count = line_count;
  m->local_start = ls;
  m->local_len = ll;
  m->local_slot = lsl;
  m->local_name = ln;
  m->local_desc = ld;
  m->local_count = local_count;
  pthread_mutex_lock(&g_mu);
  JvmtiMethod *existing = jv_find_method_locked(cls, name, desc);
  if (existing != NULL) {
    pthread_mutex_unlock(&g_mu);
    return existing;
  }
  m->next = g_methods;
  g_methods = m;
  pthread_mutex_unlock(&g_mu);
  return m;
}

static JvmtiField *jv_field_get(jc_class *cls, const char *name, const char *desc) {
  if (cls == NULL || name == NULL || desc == NULL) return NULL;
  pthread_mutex_lock(&g_mu);
  for (JvmtiField *f = g_fields; f != NULL; f = f->next) {
    if (f->cls == cls && strcmp(f->name, name) == 0 && strcmp(f->desc, desc) == 0) {
      pthread_mutex_unlock(&g_mu);
      return f;
    }
  }
  pthread_mutex_unlock(&g_mu);
  const jc_reflect_class *rc = jc_reflect_meta_for(cls);
  const jc_reflect_field *rf = NULL;
  if (rc != NULL) {
    for (int32_t i = 0; i < rc->fcount; i++) {
      if (strcmp(rc->fields[i].name, name) == 0 && strcmp(rc->fields[i].desc, desc) == 0) {
        rf = &rc->fields[i];
        break;
      }
    }
  }
  if (rf == NULL) return NULL;
  JvmtiField *f = (JvmtiField *)GC_MALLOC(sizeof(JvmtiField));
  memset(f, 0, sizeof *f);
  f->cls = cls;
  f->name = jv_dup(name);
  f->desc = jv_dup(desc);
  f->access = rf->access;
  f->is_static = (rf->access & 0x0008) != 0;
  f->offset = rf->offset;
  f->addr = rf->addr;
  pthread_mutex_lock(&g_mu);
  f->next = g_fields;
  g_fields = f;
  pthread_mutex_unlock(&g_mu);
  return f;
}

JvmtiMethod *jc_debug_method_get(jc_class *cls, const char *name, const char *desc) {
  return jv_method_get(cls, name, desc);
}
JvmtiField *jc_debug_field_get(jc_class *cls, const char *name, const char *desc) {
  return jv_field_get(cls, name, desc);
}
void jc_debug_loaded_classes(jc_class ***out, int32_t *count) {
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
    int32_t got = jc_classloader_collect_runtime_classes(all + n, cap - n);
    for (int32_t i = 0; i < got && n < cap; i++) {
      jc_class *k = all[n + i];
      if (k == NULL) continue;
      int32_t dup = 0;
      for (int32_t j = 0; j < n; j++) if (all[j] == k) { dup = 1; break; }
      if (!dup) all[n++] = k;
    }
  }
  *out = all; *count = n;
}
static int32_t jv_is_breakpoint(JvmtiMethod *m, jlocation loc) {
  pthread_mutex_lock(&g_mu);
  int32_t found = 0;
  for (JvmtiBreakpoint *b = g_breakpoints; b != NULL; b = b->next) {
    if (b->method == m && b->loc == loc) { found = 1; break; }
  }
  pthread_mutex_unlock(&g_mu);
  return found;
}

void jc_jvmti_mark_class_redefined(jc_class *k) {
  if (k == NULL) return;
  typedef struct JvmtiBpFix {
    JvmtiMethod *old;
    const char *name;
    const char *desc;
    jlocation loc;
  } JvmtiBpFix;
  JvmtiBpFix *fixes = NULL;
  int32_t nfix = 0, cap = 0;
  pthread_mutex_lock(&g_mu);
  for (JvmtiMethod *m = g_methods; m != NULL; m = m->next) {
    if (m->cls == k) m->obsolete = 1;
  }
  for (JvmtiBreakpoint *b = g_breakpoints; b != NULL; b = b->next) {
    if (b->method == NULL || b->method->cls != k) continue;
    if (nfix == cap) {
      int32_t nc = cap ? cap * 2 : 8;
      JvmtiBpFix *nf = (JvmtiBpFix *)realloc(fixes, sizeof(JvmtiBpFix) * (size_t)nc);
      if (nf == NULL) break;
      fixes = nf;
      cap = nc;
    }
    fixes[nfix].old = b->method;
    fixes[nfix].name = b->method->name;
    fixes[nfix].desc = b->method->desc;
    fixes[nfix].loc = b->loc;
    nfix++;
  }
  pthread_mutex_unlock(&g_mu);
  for (int32_t i = 0; i < nfix; i++) {
    JvmtiMethod *nm = jv_method_get(k, fixes[i].name, fixes[i].desc);
    if (nm == NULL) continue;
    pthread_mutex_lock(&g_mu);
    for (JvmtiBreakpoint *b = g_breakpoints; b != NULL; b = b->next) {
      if (b->method == fixes[i].old && b->loc == fixes[i].loc) b->method = nm;
    }
    pthread_mutex_unlock(&g_mu);
  }
  free(fixes);
}

static int32_t jv_event_enabled(JvmtiState *st, int event) {
  if (st == NULL || st->disposed || event < 0 || event >= 129) return 0;
  return st->enabled[event] != 0;
}

/* ---------------------------------------------------------- event hooks */

static int32_t g_prepare_count;
static jc_class **g_prepared;
static int32_t g_prepared_cap;

void jc_jvmti_on_class_prepare(jc_class *k) {
  if (k == NULL) return;
  pthread_mutex_lock(&g_mu);
  int32_t seen = 0;
  for (int32_t i = 0; i < g_prepare_count; i++) {
    if (g_prepared[i] == k) { seen = 1; break; }
  }
  if (!seen) {
    if (g_prepare_count == g_prepared_cap) {
      int32_t nc = g_prepared_cap ? g_prepared_cap * 2 : 32;
      jc_class **np = (jc_class **)realloc(g_prepared, sizeof(jc_class *) * (size_t)nc);
      if (np != NULL) { g_prepared = np; g_prepared_cap = nc; }
    }
    if (g_prepare_count < g_prepared_cap) g_prepared[g_prepare_count++] = k;
  }
  pthread_mutex_unlock(&g_mu);
  if (seen) return;
  jc_jdwp_on_class_prepare(k);
  if (k == NULL || __atomic_load_n(&g_active, __ATOMIC_ACQUIRE) == 0 &&
      g_states == NULL && g_bootstrap_state.magic != JVMTI_STATE_MAGIC) return;
  jthread thread = (jthread)(intptr_t)jc_thread_current();
  JNIEnv *jni = jc_jni_current_env();
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    JvmtiState *prev = tls_state;
    tls_state = st;
    if (jv_event_enabled(st, JVMTI_EVENT_CLASS_LOAD) && st->callbacks.ClassLoad) {
      st->callbacks.ClassLoad(&st->functions, jni, thread, (jclass)(intptr_t)k);
    }
    if (jv_event_enabled(st, JVMTI_EVENT_CLASS_PREPARE) && st->callbacks.ClassPrepare) {
      st->callbacks.ClassPrepare(&st->functions, jni, thread, (jclass)(intptr_t)k);
    }
    tls_state = prev;
  }
}

void jc_jvmti_method_entry(jc_class *k, const char *name, const char *desc,
                           int64_t *locals, int32_t max_locals, int32_t access) {
  if (__atomic_load_n(&g_active, __ATOMIC_ACQUIRE) == 0) return;
  JvmtiFrameCtx ctx;
  memset(&ctx, 0, sizeof ctx);
  ctx.cls = k; ctx.name = name; ctx.desc = desc; ctx.locals = locals; ctx.max_locals = max_locals;
  ctx.prev = tls_ctx;
  tls_ctx = &ctx;
  JvmtiMethod *m = jv_method_get(k, name, desc);
  jthread thread = (jthread)(intptr_t)jc_thread_current();
  JNIEnv *jni = jc_jni_current_env();
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    if (jv_event_enabled(st, JVMTI_EVENT_METHOD_ENTRY) && st->callbacks.MethodEntry) {
      JvmtiState *prev = tls_state;
      tls_state = st;
      st->callbacks.MethodEntry(&st->functions, jni, thread, (jmethodID)(intptr_t)m);
      tls_state = prev;
    }
  }
  (void)access;
  jc_jdwp_method_entry(k, name, desc, locals, max_locals);
  tls_ctx = ctx.prev;
}

void jc_jvmti_method_exit(jc_class *k, const char *name, const char *desc, int64_t retval) {
  if (__atomic_load_n(&g_active, __ATOMIC_ACQUIRE) == 0) return;
  JvmtiMethod *m = jv_method_get(k, name, desc);
  jthread thread = (jthread)(intptr_t)jc_thread_current();
  JNIEnv *jni = jc_jni_current_env();
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    if (jv_event_enabled(st, JVMTI_EVENT_METHOD_EXIT) && st->callbacks.MethodExit) {
      JvmtiState *prev = tls_state;
      tls_state = st;
      jvalue v;
      memset(&v, 0, sizeof v);
      v.j = retval;
      st->callbacks.MethodExit(&st->functions, jni, thread, (jmethodID)(intptr_t)m, JNI_FALSE, v);
      tls_state = prev;
    }
  }
  jc_jdwp_method_exit(k, name, desc);
}

void jc_jvmti_before_pc(jc_class *k, const char *name, const char *desc,
                        int32_t pc, int64_t *locals, int32_t max_locals) {
  if (__atomic_load_n(&g_active, __ATOMIC_ACQUIRE) == 0) return;
  JvmtiMethod *m = jv_method_get(k, name, desc);
  if (m == NULL) return;
  JvmtiFrameCtx ctx;
  memset(&ctx, 0, sizeof ctx);
  ctx.cls = k; ctx.name = name; ctx.desc = desc; ctx.pc = pc;
  ctx.locals = locals; ctx.max_locals = max_locals; ctx.prev = tls_ctx;
  tls_ctx = &ctx;
  jthread thread = (jthread)(intptr_t)jc_thread_current();
  JNIEnv *jni = jc_jni_current_env();
  int32_t bp = jv_is_breakpoint(m, pc);
  if (bp) {
    for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
      if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
      if (jv_event_enabled(st, JVMTI_EVENT_BREAKPOINT) && st->callbacks.Breakpoint) {
        JvmtiState *prev = tls_state;
        tls_state = st;
        st->callbacks.Breakpoint(&st->functions, jni, thread, (jmethodID)(intptr_t)m, pc);
        tls_state = prev;
      }
    }
  }
  jc_jdwp_on_breakpoint(k, name, desc, pc, locals, max_locals);
  tls_ctx = ctx.prev;
}

uint8_t *jc_jvmti_transform_raw(int64_t loader, const char *internal_name,
                                jc_class *class_being_redefined,
                                const uint8_t *src, int32_t src_len, int32_t *out_len) {
  const uint8_t *cur = src;
  int32_t cur_len = src_len;
  uint8_t *owned = NULL;
  if (!jc_jvmti_has_class_hook()) return (uint8_t *)src;
  char dotted[512];
  size_t dn = 0;
  if (internal_name != NULL) {
    for (size_t i = 0; internal_name[i] && dn + 1 < sizeof dotted; i++)
      dotted[dn++] = internal_name[i] == '/' ? '.' : internal_name[i];
  }
  dotted[dn] = '\0';
  JNIEnv *jni = jc_jni_current_env();
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    if (!jv_event_enabled(st, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK) ||
        st->callbacks.ClassFileLoadHook == NULL) continue;
    jint new_len = 0;
    unsigned char *new_data = NULL;
    JvmtiState *prev = tls_state;
    tls_state = st;
    st->callbacks.ClassFileLoadHook(&st->functions, jni,
        (jclass)(intptr_t)class_being_redefined,
        (jobject)(intptr_t)loader,
        internal_name ? dotted : NULL, NULL,
        cur_len, cur, &new_len, &new_data);
    tls_state = prev;
    if (new_data != NULL && new_len > 0) {
      uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)new_len);
      memcpy(copy, new_data, (size_t)new_len);
      owned = copy;
      cur = copy;
      cur_len = new_len;
    }
  }
  if (owned != NULL) {
    if (out_len) *out_len = cur_len;
    return owned;
  }
  if (out_len) *out_len = cur_len;
  return (uint8_t *)cur;
}

int32_t jc_jvmti_has_class_hook(void) {
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    if (jv_event_enabled(st, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK) &&
        st->callbacks.ClassFileLoadHook != NULL)
      return 1;
  }
  return 0;
}

static void jv_fire_vm_init(JvmtiState *st, jthread thread) {
  JNIEnv *jni = jc_jni_current_env();
  if (jv_event_enabled(st, JVMTI_EVENT_VM_START) && st->callbacks.VMStart)
    st->callbacks.VMStart(&st->functions, jni);
  if (jv_event_enabled(st, JVMTI_EVENT_VM_INIT) && st->callbacks.VMInit)
    st->callbacks.VMInit(&st->functions, jni, thread);
}

void jc_jvmti_vm_init(void) {
  jthread thread = (jthread)(intptr_t)jc_thread_current();
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    JvmtiState *prev = tls_state;
    tls_state = st;
    jv_fire_vm_init(st, thread);
    tls_state = prev;
  }
  jc_jdwp_vm_init();
}

void jc_jvmti_vm_death(void) {
  JNIEnv *jni = jc_jni_current_env();
  for (JvmtiState *st = &g_bootstrap_state; st != NULL; st = st->next) {
    if (st->magic != JVMTI_STATE_MAGIC || st->disposed || !st->callbacks_set) continue;
    JvmtiState *prev = tls_state;
    tls_state = st;
    if (jv_event_enabled(st, JVMTI_EVENT_VM_DEATH) && st->callbacks.VMDeath)
      st->callbacks.VMDeath(&st->functions, jni);
    tls_state = prev;
  }
  jc_jdwp_vm_death();
}

/* ----------------------------------------------------- agent loading */

void jc_jvmti_load_agent(const char *name, const char *options, int32_t is_path) {
  if (name == NULL || name[0] == '\0') return;
  if (!is_path && strcmp(name, "jdwp") == 0) {
    jc_jdwp_start(options ? options : "");
    __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);
    return;
  }
  void *handle = is_path ? jc_dl_open(name) : jc_dl_open_search(name);
  if (handle == NULL) {
    if (is_path) handle = jc_dl_open_search(name);
    if (handle == NULL) return;
  }
  typedef jint (JNICALL *OnLoadFn)(JavaVM *, char *, void *);
  OnLoadFn onload = (OnLoadFn)jc_dl_symbol(handle, "Agent_OnLoad");
  if (onload == NULL) onload = (OnLoadFn)jc_dl_symbol(handle, "Agent_OnLoad@12");
  if (onload == NULL) return;
  JvmtiState *st = (JvmtiState *)GC_MALLOC(sizeof(JvmtiState));
  memset(st, 0, sizeof *st);
  st->functions = (const struct jvmtiInterface_1_ *)g_jvmti_funcs;
  st->magic = JVMTI_STATE_MAGIC;
  pthread_mutex_lock(&g_mu);
  st->next = g_states;
  g_states = st;
  g_bootstrap_state.next = g_states;
  pthread_mutex_unlock(&g_mu);
  JvmtiState *prev = tls_state;
  tls_state = st;
  char *opts = options ? jv_dup(options) : NULL;
  jc_jni_current_env();
  onload(jc_jni_vm(), opts, NULL);
  tls_state = prev;
  __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);
}

void jc_jvmti_scan_args(int32_t argc, char **argv) {
  if (argv == NULL) return;
  for (int32_t i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (a == NULL) continue;
    if (strncmp(a, "-agentpath:", 11) == 0 || strncmp(a, "-agentpath=", 11) == 0) {
      const char *spec = a + 11;
      const char *eq = strchr(spec, '=');
      if (eq) {
        char *name = (char *)GC_MALLOC((size_t)(eq - spec) + 1);
        memcpy(name, spec, (size_t)(eq - spec));
        name[eq - spec] = 0;
        jc_jvmti_load_agent(name, eq + 1, 1);
      } else {
        jc_jvmti_load_agent(spec, NULL, 1);
      }
    } else if (strncmp(a, "-agentlib:", 10) == 0 || strncmp(a, "-agentlib=", 10) == 0) {
      const char *spec = a + 10;
      const char *eq = strchr(spec, '=');
      if (eq) {
        char *name = (char *)GC_MALLOC((size_t)(eq - spec) + 1);
        memcpy(name, spec, (size_t)(eq - spec));
        name[eq - spec] = 0;
        jc_jvmti_load_agent(name, eq + 1, 0);
      } else {
        jc_jvmti_load_agent(spec, NULL, 0);
      }
    }
  }
}

static JvmtiState *jv_any_state(void) {
  if (tls_state != NULL && tls_state->magic == JVMTI_STATE_MAGIC) return tls_state;
  pthread_mutex_lock(&g_mu);
  JvmtiState *st = g_states;
  if (st == NULL && g_bootstrap_state.magic == JVMTI_STATE_MAGIC) st = &g_bootstrap_state;
  pthread_mutex_unlock(&g_mu);
  return st;
}

void *jc_jvmti_get_env(void) {
  JvmtiState *st = jv_any_state();
  if (st == NULL) {
    memset(&g_bootstrap_state, 0, sizeof g_bootstrap_state);
    g_bootstrap_state.functions = (const struct jvmtiInterface_1_ *)g_jvmti_funcs;
    g_bootstrap_state.magic = JVMTI_STATE_MAGIC;
    st = &g_bootstrap_state;
  }
  return (void *)st;
}

/* --------------------------------------------------------- JVMTI table */

static jvmtiError JNICALL jv_SetEventNotificationMode(jvmtiEnv *env, jvmtiEventMode mode,
                                                      jvmtiEvent event, jthread thread, ...) {
  (void)thread;
  JvmtiState *st = jv_state(env);
  if (st == NULL) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  if ((int)event < 50 || (int)event > 88) return JVMTI_ERROR_INVALID_EVENT_TYPE;
  st->enabled[(int)event] = (mode == JVMTI_ENABLE) ? 1 : 0;
  jv_update_active();
  return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_GetAllThreads(jvmtiEnv *env, jint *count, jthread **threads) {
  JvmtiState *st = jv_state(env);
  if (!st || !count || !threads) return JVMTI_ERROR_NULL_POINTER;
  *count = 1;
  if (jv_alloc(st, sizeof(jthread), (unsigned char **)threads) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  (*threads)[0] = (jthread)(intptr_t)jc_thread_current();
  return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_GetAllModules(jvmtiEnv *env, jint *count, jobject **modules) {
  JvmtiState *st = jv_state(env);
  if (!st || !count || !modules) return JVMTI_ERROR_NULL_POINTER;
  *count = 0; *modules = NULL;
  return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_SuspendThread(jvmtiEnv *env, jthread t) {
  (void)env; (void)t; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_ResumeThread(jvmtiEnv *env, jthread t) {
  (void)env; (void)t; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_StopThread(jvmtiEnv *env, jthread t, jobject ex) {
  (void)env; (void)t; (void)ex; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_InterruptThread(jvmtiEnv *env, jthread t) {
  (void)env;
  if (t != NULL) jc_thread_interrupt((int64_t)(intptr_t)t);
  return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_GetThreadInfo(jvmtiEnv *env, jthread t, jvmtiThreadInfo *info) {
  JvmtiState *st = jv_state(env);
  if (!st || !info) return JVMTI_ERROR_NULL_POINTER;
  jthread th = t != NULL ? t : (jthread)(intptr_t)jc_thread_current();
  memset(info, 0, sizeof *info);
  int64_t name = jc_thread_getName((int64_t)(intptr_t)th);
  char *s = jv_utf8(name);
  info->name = jv_str_alloc(st, s ? s : "main");
  info->priority = jc_thread_priority((int64_t)(intptr_t)th);
  info->is_daemon = jc_thread_isDaemon((int64_t)(intptr_t)th) ? JNI_TRUE : JNI_FALSE;
  info->thread_group = (jthreadGroup)(intptr_t)jc_thread_getThreadGroup((int64_t)(intptr_t)th);
  info->context_class_loader = (jobject)(intptr_t)jc_thread_getContextClassLoader((int64_t)(intptr_t)th);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetOwnedMonitorInfo(jvmtiEnv *env, jthread t, jint *n, jobject **m) {
  (void)env; (void)t; if (n) *n = 0; if (m) *m = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetCurrentContendedMonitor(jvmtiEnv *env, jthread t, jobject *m) {
  (void)env; (void)t; if (m) *m = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RunAgentThread(jvmtiEnv *env, jthread t, jvmtiStartFunction proc,
                                            const void *arg, jint priority) {
  (void)env; (void)t; (void)proc; (void)arg; (void)priority; return JVMTI_ERROR_NOT_AVAILABLE;
}
static jvmtiError JNICALL jv_GetTopThreadGroups(jvmtiEnv *env, jint *n, jthreadGroup **g) {
  (void)env; if (n) *n = 0; if (g) *g = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetThreadGroupInfo(jvmtiEnv *env, jthreadGroup g, jvmtiThreadGroupInfo *i) {
  (void)env; (void)g; if (i) memset(i, 0, sizeof *i); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetThreadGroupChildren(jvmtiEnv *env, jthreadGroup g,
                                                    jint *tn, jthread **ts,
                                                    jint *gn, jthreadGroup **gs) {
  (void)env; (void)g;
  if (tn) *tn = 0; if (ts) *ts = NULL; if (gn) *gn = 0; if (gs) *gs = NULL;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetFrameCount(jvmtiEnv *env, jthread t, jint *count) {
  (void)env; (void)t; if (count) *count = 1; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetThreadState(jvmtiEnv *env, jthread t, jint *state) {
  (void)env; (void)t;
  if (state) *state = JVMTI_THREAD_STATE_ALIVE | JVMTI_THREAD_STATE_RUNNABLE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetCurrentThread(jvmtiEnv *env, jthread *t) {
  (void)env; if (!t) return JVMTI_ERROR_NULL_POINTER;
  *t = (jthread)(intptr_t)jc_thread_current(); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetFrameLocation(jvmtiEnv *env, jthread t, jint depth,
                                              jmethodID *method, jlocation *loc) {
  (void)env; (void)t; (void)depth;
  if (tls_ctx != NULL) {
    if (method) *method = (jmethodID)(intptr_t)jv_method_get(tls_ctx->cls, tls_ctx->name, tls_ctx->desc);
    if (loc) *loc = tls_ctx->pc;
  } else {
    if (method) *method = NULL; if (loc) *loc = 0;
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_NotifyFramePop(jvmtiEnv *env, jthread t, jint depth) {
  (void)env; (void)t; (void)depth; return JVMTI_ERROR_NOT_AVAILABLE;
}

#define JV_LOCAL_GET(ctype, field) \
  static jvmtiError JNICALL jv_GetLocal##field(jvmtiEnv *env, jthread t, jint depth, jint slot, ctype *value) { \
    (void)env; (void)t; (void)depth; \
    if (!value) return JVMTI_ERROR_NULL_POINTER; \
    if (tls_ctx == NULL || tls_ctx->locals == NULL || slot < 0 || slot >= tls_ctx->max_locals) return JVMTI_ERROR_INVALID_SLOT; \
    *value = (ctype)tls_ctx->locals[slot]; return JVMTI_ERROR_NONE; \
  }
#define JV_LOCAL_SET(ctype, field) \
  static jvmtiError JNICALL jv_SetLocal##field(jvmtiEnv *env, jthread t, jint depth, jint slot, ctype value) { \
    (void)env; (void)t; (void)depth; \
    if (tls_ctx == NULL || tls_ctx->locals == NULL || slot < 0 || slot >= tls_ctx->max_locals) return JVMTI_ERROR_INVALID_SLOT; \
    tls_ctx->locals[slot] = (int64_t)value; return JVMTI_ERROR_NONE; \
  }

JV_LOCAL_GET(jobject, Object)
JV_LOCAL_GET(jint, Int)
JV_LOCAL_GET(jlong, Long)
JV_LOCAL_GET(jfloat, Float)
JV_LOCAL_GET(jdouble, Double)
JV_LOCAL_SET(jobject, Object)
JV_LOCAL_SET(jint, Int)
JV_LOCAL_SET(jlong, Long)
JV_LOCAL_SET(jfloat, Float)
JV_LOCAL_SET(jdouble, Double)

static jvmtiError JNICALL jv_CreateRawMonitor(jvmtiEnv *env, const char *name,
                                              jrawMonitorID *out) {
  (void)env; if (!name || !out) return JVMTI_ERROR_NULL_POINTER;
  JvmtiRawMonitor *m = (JvmtiRawMonitor *)GC_MALLOC(sizeof *m);
  if (!m) return JVMTI_ERROR_OUT_OF_MEMORY;
  memset(m, 0, sizeof *m);
  pthread_mutex_init(&m->mu, NULL);
  pthread_cond_init(&m->cv, NULL);
  m->name = jv_dup(name);
  m->magic = 0x524d4f4e;
  pthread_mutex_lock(&g_mu);
  m->next = g_monitors; g_monitors = m;
  pthread_mutex_unlock(&g_mu);
  *out = (jrawMonitorID)m;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_DestroyRawMonitor(jvmtiEnv *env, jrawMonitorID mon) {
  (void)env; (void)mon; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RawMonitorEnter(jvmtiEnv *env, jrawMonitorID mon) {
  (void)env; JvmtiRawMonitor *m = (JvmtiRawMonitor *)mon;
  if (m) pthread_mutex_lock(&m->mu);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RawMonitorExit(jvmtiEnv *env, jrawMonitorID mon) {
  (void)env; JvmtiRawMonitor *m = (JvmtiRawMonitor *)mon;
  if (m) pthread_mutex_unlock(&m->mu);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RawMonitorWait(jvmtiEnv *env, jrawMonitorID mon, jlong millis) {
  (void)env; JvmtiRawMonitor *m = (JvmtiRawMonitor *)mon;
  if (!m) return JVMTI_ERROR_INVALID_MONITOR;
  if (millis <= 0) { jc_cond_wait(&m->cv, &m->mu); return JVMTI_ERROR_NONE; }
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += millis / 1000;
  ts.tv_nsec += (millis % 1000) * 1000000L;
  if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  jc_cond_timedwait(&m->cv, &m->mu, &ts);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RawMonitorNotify(jvmtiEnv *env, jrawMonitorID mon) {
  (void)env; JvmtiRawMonitor *m = (JvmtiRawMonitor *)mon;
  if (m) jc_cond_signal(&m->cv);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RawMonitorNotifyAll(jvmtiEnv *env, jrawMonitorID mon) {
  (void)env; JvmtiRawMonitor *m = (JvmtiRawMonitor *)mon;
  if (m) jc_cond_broadcast(&m->cv);
  return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_SetBreakpoint(jvmtiEnv *env, jmethodID method, jlocation location) {
  (void)env;
  JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (m == NULL) return JVMTI_ERROR_INVALID_METHODID;
  if (location < 0 || (m->code_len > 0 && location >= m->code_len))
    return JVMTI_ERROR_INVALID_LOCATION;
  pthread_mutex_lock(&g_mu);
  for (JvmtiBreakpoint *b = g_breakpoints; b != NULL; b = b->next) {
    if (b->method == m && b->loc == location) {
      pthread_mutex_unlock(&g_mu);
      return JVMTI_ERROR_DUPLICATE;
    }
  }
  JvmtiBreakpoint *b = (JvmtiBreakpoint *)GC_MALLOC(sizeof *b);
  b->method = m; b->loc = location; b->next = g_breakpoints; g_breakpoints = b;
  pthread_mutex_unlock(&g_mu);
  jv_update_active();
  __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);
  return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_ClearBreakpoint(jvmtiEnv *env, jmethodID method, jlocation location) {
  (void)env;
  JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (m == NULL) return JVMTI_ERROR_INVALID_METHODID;
  pthread_mutex_lock(&g_mu);
  JvmtiBreakpoint **pp = &g_breakpoints;
  while (*pp != NULL) {
    if ((*pp)->method == m && (*pp)->loc == location) {
      *pp = (*pp)->next;
      pthread_mutex_unlock(&g_mu);
      jv_update_active();
      return JVMTI_ERROR_NONE;
    }
    pp = &(*pp)->next;
  }
  pthread_mutex_unlock(&g_mu);
  return JVMTI_ERROR_NOT_FOUND;
}

static jvmtiError JNICALL jv_GetNamedModule(jvmtiEnv *env, jobject loader,
                                            const char *pkg, jobject *module) {
  (void)env; (void)loader; (void)pkg; if (module) *module = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsModifiableClass(jvmtiEnv *env, jclass klass, jboolean *out) {
  (void)env;
  if (!klass || !out) return JVMTI_ERROR_NULL_POINTER;
  jc_class *k = (jc_class *)(intptr_t)klass;
  int32_t mod = k->kind != JC_KIND_ARRAY && k->kind != JC_KIND_PRIMITIVE &&
                !jc_dynamic_is_hidden(k) &&
                (jc_dynamic_is_class(k) || jc_aot_class_has_bytes(k));
  *out = mod ? JNI_TRUE : JNI_FALSE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_Allocate(jvmtiEnv *env, jlong size, unsigned char **mem) {
  JvmtiState *st = jv_state(env);
  if (!st) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  return jv_alloc(st, (size_t)size, mem);
}
static jvmtiError JNICALL jv_Deallocate(jvmtiEnv *env, unsigned char *mem) {
  (void)env; if (mem) GC_FREE(mem); return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL jv_GetClassSignature(jvmtiEnv *env, jclass klass,
                                               char **sig, char **generic) {
  JvmtiState *st = jv_state(env);
  if (!st || !klass) return JVMTI_ERROR_INVALID_CLASS;
  char buf[1024];
  jv_class_signature((jc_class *)(intptr_t)klass, buf, sizeof buf);
  if (sig) *sig = jv_str_alloc(st, buf);
  if (generic) *generic = NULL;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassStatus(jvmtiEnv *env, jclass klass, jint *status) {
  (void)env;
  if (!klass || !status) return JVMTI_ERROR_NULL_POINTER;
  jc_class *k = (jc_class *)(intptr_t)klass;
  if (k->kind == JC_KIND_ARRAY) *status = JVMTI_CLASS_STATUS_ARRAY | JVMTI_CLASS_STATUS_PREPARED;
  else if (k->kind == JC_KIND_PRIMITIVE) *status = JVMTI_CLASS_STATUS_PRIMITIVE;
  else *status = JVMTI_CLASS_STATUS_VERIFIED | JVMTI_CLASS_STATUS_PREPARED | JVMTI_CLASS_STATUS_INITIALIZED;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetSourceFileName(jvmtiEnv *env, jclass klass, char **name) {
  JvmtiState *st = jv_state(env);
  if (!st || !klass) return JVMTI_ERROR_INVALID_CLASS;
  if (!name) return JVMTI_ERROR_NULL_POINTER;
  jc_class *k = (jc_class *)(intptr_t)klass;
  const char *src = jc_debug_source_file(k);
  if (src == NULL) { *name = NULL; return JVMTI_ERROR_ABSENT_INFORMATION; }
  *name = jv_str_alloc(st, src);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassModifiers(jvmtiEnv *env, jclass klass, jint *mods) {
  (void)env;
  if (!klass || !mods) return JVMTI_ERROR_NULL_POINTER;
  *mods = ((jc_class *)(intptr_t)klass)->access_flags;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassMethods(jvmtiEnv *env, jclass klass, jint *count,
                                             jmethodID **methods) {
  JvmtiState *st = jv_state(env);
  if (!st || !klass || !count || !methods) return JVMTI_ERROR_NULL_POINTER;
  jc_class *k = (jc_class *)(intptr_t)klass;
  const jc_reflect_class *rc = jc_reflect_meta_for(k);
  int32_t n = rc ? rc->mcount : 0;
  *count = n;
  if (n == 0) { *methods = NULL; return JVMTI_ERROR_NONE; }
  if (jv_alloc(st, sizeof(jmethodID) * (size_t)n, (unsigned char **)methods) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  for (int32_t i = 0; i < n; i++) {
    JvmtiMethod *m = jv_method_get(k, rc->methods[i].name, rc->methods[i].desc);
    (*methods)[i] = (jmethodID)(intptr_t)m;
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassFields(jvmtiEnv *env, jclass klass, jint *count,
                                            jfieldID **fields) {
  JvmtiState *st = jv_state(env);
  if (!st || !klass || !count || !fields) return JVMTI_ERROR_NULL_POINTER;
  jc_class *k = (jc_class *)(intptr_t)klass;
  const jc_reflect_class *rc = jc_reflect_meta_for(k);
  int32_t n = rc ? rc->fcount : 0;
  *count = n;
  if (n == 0) { *fields = NULL; return JVMTI_ERROR_NONE; }
  if (jv_alloc(st, sizeof(jfieldID) * (size_t)n, (unsigned char **)fields) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  for (int32_t i = 0; i < n; i++) {
    JvmtiField *f = jv_field_get(k, rc->fields[i].name, rc->fields[i].desc);
    (*fields)[i] = (jfieldID)(intptr_t)f;
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetImplementedInterfaces(jvmtiEnv *env, jclass klass, jint *count,
                                                      jclass **ifaces) {
  JvmtiState *st = jv_state(env);
  if (!st || !klass || !count || !ifaces) return JVMTI_ERROR_NULL_POINTER;
  jc_class *k = (jc_class *)(intptr_t)klass;
  int32_t n = k->interfaces_count;
  *count = n;
  if (n == 0) { *ifaces = NULL; return JVMTI_ERROR_NONE; }
  if (jv_alloc(st, sizeof(jclass) * (size_t)n, (unsigned char **)ifaces) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  for (int32_t i = 0; i < n; i++)
    (*ifaces)[i] = (jclass)(intptr_t)k->interfaces[i];
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsInterface(jvmtiEnv *env, jclass klass, jboolean *out) {
  (void)env; if (!klass || !out) return JVMTI_ERROR_NULL_POINTER;
  *out = (((jc_class *)(intptr_t)klass)->access_flags & 0x0200) ? JNI_TRUE : JNI_FALSE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsArrayClass(jvmtiEnv *env, jclass klass, jboolean *out) {
  (void)env; if (!klass || !out) return JVMTI_ERROR_NULL_POINTER;
  *out = ((jc_class *)(intptr_t)klass)->kind == JC_KIND_ARRAY ? JNI_TRUE : JNI_FALSE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassLoader(jvmtiEnv *env, jclass klass, jobject *loader) {
  (void)env; if (!klass || !loader) return JVMTI_ERROR_NULL_POINTER;
  *loader = (jobject)(intptr_t)jc_class_get_classloader((int64_t)(intptr_t)klass);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetObjectHashCode(jvmtiEnv *env, jobject obj, jint *hash) {
  (void)env; if (!obj || !hash) return JVMTI_ERROR_NULL_POINTER;
  *hash = jc_obj_hashCode((int64_t)(intptr_t)obj);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetObjectMonitorUsage(jvmtiEnv *env, jobject obj,
                                                   jvmtiMonitorUsage *info) {
  (void)env; (void)obj; if (info) memset(info, 0, sizeof *info); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetFieldName(jvmtiEnv *env, jclass klass, jfieldID field,
                                          char **name, char **sig, char **generic) {
  (void)env; (void)klass; JvmtiState *st = jv_state(env);
  JvmtiField *f = (JvmtiField *)(intptr_t)field;
  if (!st || !f) return JVMTI_ERROR_INVALID_FIELDID;
  if (name) *name = jv_str_alloc(st, f->name);
  if (sig) *sig = jv_str_alloc(st, f->desc);
  if (generic) *generic = NULL;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetFieldDeclaringClass(jvmtiEnv *env, jclass k, jfieldID field,
                                                    jclass *decl) {
  (void)env; (void)k; JvmtiField *f = (JvmtiField *)(intptr_t)field;
  if (!f || !decl) return JVMTI_ERROR_INVALID_FIELDID;
  *decl = (jclass)(intptr_t)f->cls; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetFieldModifiers(jvmtiEnv *env, jclass k, jfieldID field, jint *mods) {
  (void)env; (void)k; JvmtiField *f = (JvmtiField *)(intptr_t)field;
  if (!f || !mods) return JVMTI_ERROR_INVALID_FIELDID;
  *mods = f->access; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsFieldSynthetic(jvmtiEnv *env, jclass k, jfieldID field, jboolean *out) {
  (void)env; (void)k; (void)field; if (out) *out = JNI_FALSE; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetMethodName(jvmtiEnv *env, jmethodID method, char **name,
                                           char **sig, char **generic) {
  JvmtiState *st = jv_state(env);
  JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!st || !m) return JVMTI_ERROR_INVALID_METHODID;
  if (name) *name = jv_str_alloc(st, m->name);
  if (sig) *sig = jv_str_alloc(st, m->desc);
  if (generic) *generic = NULL;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetMethodDeclaringClass(jvmtiEnv *env, jmethodID method, jclass *decl) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m || !decl) return JVMTI_ERROR_INVALID_METHODID;
  *decl = (jclass)(intptr_t)m->cls; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetMethodModifiers(jvmtiEnv *env, jmethodID method, jint *mods) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m || !mods) return JVMTI_ERROR_INVALID_METHODID;
  *mods = m->access; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetMaxLocals(jvmtiEnv *env, jmethodID method, jint *max) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m || !max) return JVMTI_ERROR_INVALID_METHODID;
  *max = m->max_locals; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetArgumentsSize(jvmtiEnv *env, jmethodID method, jint *size) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m || !size) return JVMTI_ERROR_INVALID_METHODID;
  *size = m->arg_slots; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetLineNumberTable(jvmtiEnv *env, jmethodID method,
                                                jint *count, jvmtiLineNumberEntry **table) {
  JvmtiState *st = jv_state(env);
  JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!st || !m || !count || !table) return JVMTI_ERROR_INVALID_METHODID;
  if (m->line_count <= 0) { *count = 0; *table = NULL; return JVMTI_ERROR_ABSENT_INFORMATION; }
  if (jv_alloc(st, sizeof(jvmtiLineNumberEntry) * (size_t)m->line_count,
               (unsigned char **)table) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  *count = m->line_count;
  for (int32_t i = 0; i < m->line_count; i++) {
    (*table)[i].start_location = m->line_bci ? m->line_bci[i] : 0;
    (*table)[i].line_number = m->line_num ? m->line_num[i] : 0;
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetMethodLocation(jvmtiEnv *env, jmethodID method,
                                               jlocation *start, jlocation *end) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m) return JVMTI_ERROR_INVALID_METHODID;
  if (start) *start = 0;
  if (end) *end = m->code_len > 0 ? m->code_len - 1 : 0;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetLocalVariableTable(jvmtiEnv *env, jmethodID method,
                                                   jint *count, jvmtiLocalVariableEntry **table) {
  JvmtiState *st = jv_state(env);
  JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!st || !m || !count || !table) return JVMTI_ERROR_INVALID_METHODID;
  if (m->local_count <= 0) { *count = 0; *table = NULL; return JVMTI_ERROR_ABSENT_INFORMATION; }
  if (jv_alloc(st, sizeof(jvmtiLocalVariableEntry) * (size_t)m->local_count,
               (unsigned char **)table) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  *count = m->local_count;
  for (int32_t i = 0; i < m->local_count; i++) {
    jvmtiLocalVariableEntry *e = &(*table)[i];
    e->start_location = m->local_start ? m->local_start[i] : 0;
    e->length = m->local_len ? m->local_len[i] : 0;
    e->name = jv_str_alloc(st, m->local_name ? m->local_name[i] : "");
    e->signature = jv_str_alloc(st, m->local_desc ? m->local_desc[i] : "");
    e->generic_signature = NULL;
    e->slot = m->local_slot ? m->local_slot[i] : 0;
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetNativeMethodPrefix(jvmtiEnv *env, jvmtiHeapReferenceKind k, const char *p) {
  (void)env; (void)k; (void)p; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetNativeMethodPrefixes(jvmtiEnv *env, jint n, char **p) {
  (void)env; (void)n; (void)p; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetBytecodes(jvmtiEnv *env, jmethodID method, jint *bytes,
                                          unsigned char **buf) {
  JvmtiState *st = jv_state(env);
  JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!st || !m || !bytes || !buf) return JVMTI_ERROR_INVALID_METHODID;
  if (m->code == NULL || m->code_len <= 0) { *bytes = 0; *buf = NULL; return JVMTI_ERROR_ABSENT_INFORMATION; }
  if (jv_alloc(st, (size_t)m->code_len, buf) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  memcpy(*buf, m->code, (size_t)m->code_len);
  *bytes = m->code_len;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsMethodNative(jvmtiEnv *env, jmethodID method, jboolean *out) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m) return JVMTI_ERROR_INVALID_METHODID;
  if (out) *out = (m->access & 0x0100) ? JNI_TRUE : JNI_FALSE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsMethodSynthetic(jvmtiEnv *env, jmethodID method, jboolean *out) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m) return JVMTI_ERROR_INVALID_METHODID;
  if (out) *out = (m->access & 0x1000) ? JNI_TRUE : JNI_FALSE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetLoadedClasses(jvmtiEnv *env, jint *count, jclass **classes) {
  JvmtiState *st = jv_state(env);
  if (!st || !count || !classes) return JVMTI_ERROR_NULL_POINTER;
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
    int32_t got = jc_classloader_collect_runtime_classes(all + n, cap - n);
    for (int32_t i = 0; i < got && n < cap; i++) {
      jc_class *k = all[n + i];
      if (k == NULL) continue;
      int32_t dup = 0;
      for (int32_t j = 0; j < n; j++) if (all[j] == k) { dup = 1; break; }
      if (!dup) all[n++] = k;
    }
  }
  if (jv_alloc(st, sizeof(jclass) * (size_t)(n > 0 ? n : 1), (unsigned char **)classes) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  for (int32_t i = 0; i < n; i++) (*classes)[i] = (jclass)(intptr_t)all[i];
  *count = n;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassLoaderClasses(jvmtiEnv *env, jobject loader,
                                                   jint *count, jclass **classes) {
  JvmtiState *st = jv_state(env);
  if (!st || !count || !classes) return JVMTI_ERROR_NULL_POINTER;
  jint alln = 0; jclass *all = NULL;
  jv_GetLoadedClasses(env, &alln, &all);
  int32_t n = 0;
  for (jint i = 0; i < alln; i++) {
    int64_t l = jc_class_get_classloader((int64_t)(intptr_t)all[i]);
    if ((int64_t)(intptr_t)loader == l) n++;
  }
  if (jv_alloc(st, sizeof(jclass) * (size_t)(n > 0 ? n : 1), (unsigned char **)classes) != JVMTI_ERROR_NONE)
    return JVMTI_ERROR_OUT_OF_MEMORY;
  int32_t at = 0;
  for (jint i = 0; i < alln; i++) {
    int64_t l = jc_class_get_classloader((int64_t)(intptr_t)all[i]);
    if ((int64_t)(intptr_t)loader == l) (*classes)[at++] = all[i];
  }
  *count = n;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_PopFrame(jvmtiEnv *env, jthread t) {
  (void)env; (void)t; return JVMTI_ERROR_NOT_AVAILABLE;
}
static jvmtiError JNICALL jv_ForceEarlyReturn(jvmtiEnv *env, jthread t, jobject v) {
  (void)env; (void)t; (void)v; return JVMTI_ERROR_NOT_AVAILABLE;
}
static jvmtiError jv_aot_redef_error(int32_t code) {
  switch (code) {
    case 0: return JVMTI_ERROR_NONE;
    case 2: return JVMTI_ERROR_INVALID_CLASS_FORMAT;
    case 3: return JVMTI_ERROR_INVALID_CLASS;
    case 4: return JVMTI_ERROR_UNSUPPORTED_REDEFINITION_HIERARCHY_CHANGED;
    case 5: return JVMTI_ERROR_UNSUPPORTED_REDEFINITION_SCHEMA_CHANGED;
    default: return JVMTI_ERROR_UNMODIFIABLE_CLASS;
  }
}
static jvmtiError JNICALL jv_RedefineClasses(jvmtiEnv *env, jint count,
                                             const jvmtiClassDefinition *defs) {
  if (!env || !defs) return JVMTI_ERROR_NULL_POINTER;
  if (count < 0) return JVMTI_ERROR_ILLEGAL_ARGUMENT;
  for (jint i = 0; i < count; i++) {
    jc_class *k = (jc_class *)(intptr_t)defs[i].klass;
    if (k == NULL || defs[i].class_bytes == NULL || defs[i].class_byte_count <= 0)
      return JVMTI_ERROR_INVALID_CLASS;
    if ((!jc_dynamic_is_class(k) && !jc_aot_class_has_bytes(k)) ||
        jc_dynamic_is_hidden(k))
      return JVMTI_ERROR_UNMODIFIABLE_CLASS;
    if (jc_aot_class_has_bytes(k)) {
      char msg[512];
      int32_t v = jc_aot_validate_redefine(k, defs[i].class_bytes,
                                           defs[i].class_byte_count,
                                           msg, (int32_t)sizeof msg);
      if (v != 0) return jv_aot_redef_error(v);
    }
  }
  for (jint i = 0; i < count; i++) {
    jc_class *k = (jc_class *)(intptr_t)defs[i].klass;
    uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)defs[i].class_byte_count);
    memcpy(copy, defs[i].class_bytes, (size_t)defs[i].class_byte_count);
    jc_dynamic_redefine_class_bytes(k, copy, defs[i].class_byte_count);
    jc_jvmti_mark_class_redefined(k);
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RetransformClasses(jvmtiEnv *env, jint count,
                                                const jclass *classes) {
  if (!env || !classes) return JVMTI_ERROR_NULL_POINTER;
  for (jint i = 0; i < count; i++) {
    jc_class *k = (jc_class *)(intptr_t)classes[i];
    if (k == NULL) return JVMTI_ERROR_INVALID_CLASS;
    if ((!jc_dynamic_is_class(k) && !jc_aot_class_has_bytes(k)) ||
        jc_dynamic_is_hidden(k))
      return JVMTI_ERROR_UNMODIFIABLE_CLASS;
    const uint8_t *orig = NULL; int32_t orig_len = 0;
    if (!jc_dynamic_original_bytes(k, &orig, &orig_len) || orig == NULL)
      return JVMTI_ERROR_ABSENT_INFORMATION;
    int32_t out_len = orig_len;
    int64_t loader = jc_class_get_classloader((int64_t)(intptr_t)k);
    uint8_t *out = jc_instrument_transform_raw(loader, k->name, k, 1, orig, orig_len, &out_len);
    if (out != NULL) {
      if (jc_aot_class_has_bytes(k)) {
        char msg[512];
        int32_t v = jc_aot_validate_redefine(k, out, out_len,
                                             msg, (int32_t)sizeof msg);
        if (v != 0) return jv_aot_redef_error(v);
      }
      uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)out_len);
      memcpy(copy, out, (size_t)out_len);
      jc_dynamic_redefine_class_bytes(k, copy, out_len);
      jc_jvmti_mark_class_redefined(k);
    }
  }
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetVersionNumber(jvmtiEnv *env, jint *version) {
  (void)env; if (!version) return JVMTI_ERROR_NULL_POINTER;
  *version = JVMTI_VERSION_1_2; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetCapabilities(jvmtiEnv *env, jvmtiCapabilities *caps) {
  JvmtiState *st = jv_state(env);
  if (!st || !caps) return JVMTI_ERROR_NULL_POINTER;
  *caps = st->caps; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetPotentialCapabilities(jvmtiEnv *env, jvmtiCapabilities *caps) {
  (void)env; if (!caps) return JVMTI_ERROR_NULL_POINTER;
  memset(caps, 0, sizeof *caps);
  caps->can_get_bytecodes = 1;
  caps->can_get_source_file_name = 1;
  caps->can_get_line_numbers = 1;
  caps->can_access_local_variables = 1;
  caps->can_generate_breakpoint_events = 1;
  caps->can_generate_method_entry_events = 1;
  caps->can_generate_method_exit_events = 1;
  caps->can_generate_all_class_hook_events = 1;
  caps->can_redefine_classes = 1;
  caps->can_retransform_classes = 1;
  caps->can_suspend = 1;
  caps->can_tag_objects = 1;
  caps->can_get_source_debug_extension = 1;
  caps->can_get_synthetic_attribute = 1;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_AddCapabilities(jvmtiEnv *env, const jvmtiCapabilities *caps) {
  JvmtiState *st = jv_state(env);
  if (!st || !caps) return JVMTI_ERROR_NULL_POINTER;
  const unsigned char *src = (const unsigned char *)caps;
  unsigned char *dst = (unsigned char *)&st->caps;
  for (size_t i = 0; i < sizeof st->caps; i++) dst[i] |= src[i];
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_RelinquishCapabilities(jvmtiEnv *env, const jvmtiCapabilities *caps) {
  (void)env; (void)caps; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetSourceDebugExtension(jvmtiEnv *env, jclass k, char **ext) {
  (void)env; (void)k; if (ext) *ext = NULL; return JVMTI_ERROR_ABSENT_INFORMATION;
}
static jvmtiError JNICALL jv_IsMethodObsolete(jvmtiEnv *env, jmethodID method, jboolean *out) {
  (void)env; JvmtiMethod *m = (JvmtiMethod *)(intptr_t)method;
  if (!m) return JVMTI_ERROR_INVALID_METHODID;
  if (out) *out = m->obsolete ? JNI_TRUE : JNI_FALSE;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SuspendThreadList(jvmtiEnv *env, jint n, const jthread *ts, jvmtiError *res) {
  (void)env; (void)n; (void)ts; (void)res; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_ResumeThreadList(jvmtiEnv *env, jint n, const jthread *ts, jvmtiError *res) {
  (void)env; (void)n; (void)ts; (void)res; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_ModuleAdd(jvmtiEnv *env, jobject mod, jint n, const jobject *x) {
  (void)env; (void)mod; (void)n; (void)x; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_IsModifiableModule(jvmtiEnv *env, jobject mod, jboolean *out) {
  (void)env; if (!mod) return JVMTI_ERROR_INVALID_MODULE;
  if (out) *out = JNI_TRUE; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetAllStackTraces(jvmtiEnv *env, jint max, jint *count, jvmtiStackInfo **out) {
  (void)env; (void)max; if (count) *count = 0; if (out) *out = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetThreadListStackTraces(jvmtiEnv *env, jint n, const jthread *ts,
                                                      jint max, jvmtiStackInfo **out) {
  (void)env; (void)n; (void)ts; (void)max; if (out) *out = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetThreadLocalStorage(jvmtiEnv *env, jthread t, void **data) {
  (void)env; (void)t; if (!data) return JVMTI_ERROR_NULL_POINTER;
  *data = tls_state ? tls_state->local_storage : NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetThreadLocalStorage(jvmtiEnv *env, jthread t, const void *data) {
  (void)t; JvmtiState *st = jv_state(env);
  if (!st) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  st->local_storage = (void *)data; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetStackTrace(jvmtiEnv *env, jthread t, jint start, jint max,
                                           jvmtiFrameInfo *frames, jint *count) {
  (void)t; (void)start;
  if (!count || !frames) return JVMTI_ERROR_NULL_POINTER;
  JvmtiState *st = jv_state(env);
  if (!st) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  int32_t n = 0;
  if (tls_ctx != NULL && max > 0) {
    JvmtiMethod *m = jv_method_get(tls_ctx->cls, tls_ctx->name, tls_ctx->desc);
    frames[n].method = (jmethodID)(intptr_t)m;
    frames[n].location = tls_ctx->pc;
    n = 1;
  }
  *count = n; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetTag(jvmtiEnv *env, jobject obj, jlong *tag) {
  (void)env; if (!obj || !tag) return JVMTI_ERROR_NULL_POINTER;
  *tag = 0; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetTag(jvmtiEnv *env, jobject obj, jlong tag) {
  (void)env; (void)obj; (void)tag; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_ForceGarbageCollection(jvmtiEnv *env) {
  (void)env; jc_system_gc(); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetObjectsWithTags(jvmtiEnv *env, jint n, const jlong *tags,
                                                jint *count, jobject **objs) {
  (void)env; (void)n; (void)tags; if (count) *count = 0; if (objs) *objs = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SuspendAllVirtualThreads(jvmtiEnv *env, jint n, const jthread *ts, jvmtiError *res) {
  (void)env; (void)n; (void)ts; (void)res; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_ResumeAllVirtualThreads(jvmtiEnv *env, jint n, const jthread *ts, jvmtiError *res) {
  (void)env; (void)n; (void)ts; (void)res; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetJNIFunctionTable(jvmtiEnv *env, const jniNativeInterface *t) {
  (void)env; (void)t; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetJNIFunctionTable(jvmtiEnv *env, jniNativeInterface **t) {
  (void)env; if (!t) return JVMTI_ERROR_NULL_POINTER;
  *t = (jniNativeInterface *)jc_jni_current_env(); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetEventCallbacks(jvmtiEnv *env, const jvmtiEventCallbacks *callbacks,
                                               jint size) {
  JvmtiState *st = jv_state(env);
  if (!st) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  if (size < 0) return JVMTI_ERROR_ILLEGAL_ARGUMENT;
  memset(&st->callbacks, 0, sizeof st->callbacks);
  if (callbacks != NULL) {
    size_t n = (size_t)size;
    if (n > sizeof st->callbacks) n = sizeof st->callbacks;
    memcpy(&st->callbacks, callbacks, n);
    st->callbacks_set = 1;
  } else {
    st->callbacks_set = 0;
  }
  jv_update_active();
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GenerateEvents(jvmtiEnv *env, jvmtiEvent event) {
  (void)env; (void)event; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetExtensionFunctions(jvmtiEnv *env, jint *n,
                                                   jvmtiExtensionFunctionInfo **ext) {
  (void)env; if (n) *n = 0; if (ext) *ext = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetExtensionEvents(jvmtiEnv *env, jint *n,
                                                jvmtiExtensionEventInfo **ext) {
  (void)env; if (n) *n = 0; if (ext) *ext = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetExtensionEventCallback(jvmtiEnv *env, jint idx, jvmtiExtensionEvent cb) {
  (void)env; (void)idx; (void)cb; return JVMTI_ERROR_NOT_AVAILABLE;
}
static jvmtiError JNICALL jv_DisposeEnvironment(jvmtiEnv *env) {
  JvmtiState *st = jv_state(env);
  if (!st) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  st->disposed = 1; jv_update_active(); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetErrorName(jvmtiEnv *env, jvmtiError err, char **name) {
  JvmtiState *st = jv_state(env);
  if (!st || !name) return JVMTI_ERROR_NULL_POINTER;
  const char *n = "JVMTI_ERROR_UNKNOWN";
  switch (err) {
    case JVMTI_ERROR_NONE: n = "JVMTI_ERROR_NONE"; break;
    case JVMTI_ERROR_INVALID_ENVIRONMENT: n = "JVMTI_ERROR_INVALID_ENVIRONMENT"; break;
    case JVMTI_ERROR_INVALID_THREAD: n = "JVMTI_ERROR_INVALID_THREAD"; break;
    case JVMTI_ERROR_INVALID_CLASS: n = "JVMTI_ERROR_INVALID_CLASS"; break;
    case JVMTI_ERROR_INVALID_METHODID: n = "JVMTI_ERROR_INVALID_METHODID"; break;
    case JVMTI_ERROR_INVALID_FIELDID: n = "JVMTI_ERROR_INVALID_FIELDID"; break;
    case JVMTI_ERROR_INVALID_LOCATION: n = "JVMTI_ERROR_INVALID_LOCATION"; break;
    case JVMTI_ERROR_NULL_POINTER: n = "JVMTI_ERROR_NULL_POINTER"; break;
    case JVMTI_ERROR_NOT_AVAILABLE: n = "JVMTI_ERROR_NOT_AVAILABLE"; break;
    case JVMTI_ERROR_UNMODIFIABLE_CLASS: n = "JVMTI_ERROR_UNMODIFIABLE_CLASS"; break;
    case JVMTI_ERROR_DUPLICATE: n = "JVMTI_ERROR_DUPLICATE"; break;
    case JVMTI_ERROR_NOT_FOUND: n = "JVMTI_ERROR_NOT_FOUND"; break;
    default: break;
  }
  *name = jv_str_alloc(st, n);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetJLocationFormat(jvmtiEnv *env, jvmtiJlocationFormat *fmt) {
  (void)env; if (!fmt) return JVMTI_ERROR_NULL_POINTER;
  *fmt = JVMTI_JLOCATION_JVMBCI; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetSystemProperties(jvmtiEnv *env, jobject *props) {
  (void)env; if (!props) return JVMTI_ERROR_NULL_POINTER;
  *props = (jobject)(intptr_t)jc_system_getProperties(); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetSystemProperty(jvmtiEnv *env, const char *name, char **value) {
  (void)env; if (!name || !value) return JVMTI_ERROR_NULL_POINTER;
  int64_t key = jv_str(name);
  int64_t v = jc_system_getProperty(key);
  if (v == 0) { *value = NULL; return JVMTI_ERROR_NOT_FOUND; }
  char *u = jv_utf8(v);
  *value = jv_dup(u ? u : "");
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetSystemProperty(jvmtiEnv *env, const char *name, const char *value) {
  (void)env; if (!name) return JVMTI_ERROR_NULL_POINTER;
  jc_system_setProperty(jv_str(name), value ? jv_str(value) : 0);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetPhase(jvmtiEnv *env, jvmtiPhase *phase) {
  (void)env; if (!phase) return JVMTI_ERROR_NULL_POINTER;
  *phase = JVMTI_PHASE_LIVE; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetTimerInfo(jvmtiEnv *env, jvmtiTimerInfo *info) {
  (void)env; if (!info) return JVMTI_ERROR_NULL_POINTER;
  memset(info, 0, sizeof *info); info->max_value = 0x7fffffffffffffffLL;
  info->may_skip_forward = JNI_TRUE; info->may_skip_backward = JNI_FALSE;
  info->kind = JVMTI_TIMER_ELAPSED; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetTime(jvmtiEnv *env, jlong *nanos) {
  (void)env; if (!nanos) return JVMTI_ERROR_NULL_POINTER;
  *nanos = jc_system_nanoTime(); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetAvailableProcessors(jvmtiEnv *env, jint *count) {
  (void)env; if (!count) return JVMTI_ERROR_NULL_POINTER;
  *count = jc_runtime_availableProcessors(0); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetClassVersionNumbers(jvmtiEnv *env, jclass klass,
                                                    jint *minor, jint *major) {
  (void)env; (void)klass;
  if (minor) *minor = 0; if (major) *major = 52;
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetConstantPool(jvmtiEnv *env, jclass klass, jint *count,
                                             jint *bytes, unsigned char **buf) {
  (void)env; (void)klass;
  if (count) *count = 0; if (bytes) *bytes = 0; if (buf) *buf = NULL;
  return JVMTI_ERROR_ABSENT_INFORMATION;
}
static jvmtiError JNICALL jv_GetEnvironmentLocalStorage(jvmtiEnv *env, void **data) {
  JvmtiState *st = jv_state(env);
  if (!st || !data) return JVMTI_ERROR_NULL_POINTER;
  *data = st->local_storage; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetEnvironmentLocalStorage(jvmtiEnv *env, const void *data) {
  JvmtiState *st = jv_state(env);
  if (!st) return JVMTI_ERROR_INVALID_ENVIRONMENT;
  st->local_storage = (void *)data; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_AddToBootstrapClassLoaderSearch(jvmtiEnv *env, const char *seg) {
  (void)env; if (!seg) return JVMTI_ERROR_NULL_POINTER;
  jc_classloader_append_search_path(0, seg); return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetVerboseFlag(jvmtiEnv *env, jvmtiVerboseFlag flag, jboolean v) {
  (void)env; (void)flag; (void)v; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_AddToSystemClassLoaderSearch(jvmtiEnv *env, const char *seg) {
  (void)env; if (!seg) return JVMTI_ERROR_NULL_POINTER;
  jc_classloader_append_search_path(jc_classloader_system_loader(), seg);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetOwnedMonitorStackDepthInfo(jvmtiEnv *env, jthread t,
                                                           jint *n, jvmtiMonitorStackDepthInfo **out) {
  (void)env; (void)t; if (n) *n = 0; if (out) *out = NULL; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetObjectSize(jvmtiEnv *env, jobject obj, jlong *size) {
  (void)env; if (!obj || !size) return JVMTI_ERROR_NULL_POINTER;
  *size = jc_instrument_get_object_size(0, (int64_t)(intptr_t)obj);
  return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_GetLocalInstance(jvmtiEnv *env, jthread t, jint depth, jobject *v) {
  (void)env; (void)t; (void)depth;
  if (!v) return JVMTI_ERROR_NULL_POINTER;
  if (tls_ctx == NULL || tls_ctx->locals == NULL) return JVMTI_ERROR_INVALID_SLOT;
  *v = (jobject)(intptr_t)tls_ctx->locals[0]; return JVMTI_ERROR_NONE;
}
static jvmtiError JNICALL jv_SetHeapSamplingInterval(jvmtiEnv *env, jint interval) {
  (void)env; (void)interval; return JVMTI_ERROR_NONE;
}

static void jv_init_table(void) {
  static int done;
  if (done) return;
  done = 1;
  for (int i = 0; i < 156; i++) g_jvmti_funcs[i] = (void *)jvmti_stub;
  int i = 0;
#define F(idx, fn) g_jvmti_funcs[(idx) - 1] = (void *)(fn)
  F(2, jv_SetEventNotificationMode); F(3, jv_GetAllModules); F(4, jv_GetAllThreads);
  F(5, jv_SuspendThread); F(6, jv_ResumeThread); F(7, jv_StopThread); F(8, jv_InterruptThread);
  F(9, jv_GetThreadInfo); F(10, jv_GetOwnedMonitorInfo); F(11, jv_GetCurrentContendedMonitor);
  F(12, jv_RunAgentThread); F(13, jv_GetTopThreadGroups); F(14, jv_GetThreadGroupInfo);
  F(15, jv_GetThreadGroupChildren); F(16, jv_GetFrameCount); F(17, jv_GetThreadState);
  F(18, jv_GetCurrentThread); F(19, jv_GetFrameLocation); F(20, jv_NotifyFramePop);
  F(21, jv_GetLocalObject); F(22, jv_GetLocalInt); F(23, jv_GetLocalLong);
  F(24, jv_GetLocalFloat); F(25, jv_GetLocalDouble); F(26, jv_SetLocalObject);
  F(27, jv_SetLocalInt); F(28, jv_SetLocalLong); F(29, jv_SetLocalFloat); F(30, jv_SetLocalDouble);
  F(31, jv_CreateRawMonitor); F(32, jv_DestroyRawMonitor); F(33, jv_RawMonitorEnter);
  F(34, jv_RawMonitorExit); F(35, jv_RawMonitorWait); F(36, jv_RawMonitorNotify);
  F(37, jv_RawMonitorNotifyAll); F(38, jv_SetBreakpoint); F(39, jv_ClearBreakpoint);
  F(40, jv_GetNamedModule); F(45, jv_IsModifiableClass); F(46, jv_Allocate); F(47, jv_Deallocate);
  F(48, jv_GetClassSignature); F(49, jv_GetClassStatus); F(50, jv_GetSourceFileName);
  F(51, jv_GetClassModifiers); F(52, jv_GetClassMethods); F(53, jv_GetClassFields);
  F(54, jv_GetImplementedInterfaces); F(55, jv_IsInterface); F(56, jv_IsArrayClass);
  F(57, jv_GetClassLoader); F(58, jv_GetObjectHashCode); F(59, jv_GetObjectMonitorUsage);
  F(60, jv_GetFieldName); F(61, jv_GetFieldDeclaringClass); F(62, jv_GetFieldModifiers);
  F(63, jv_IsFieldSynthetic); F(64, jv_GetMethodName); F(65, jv_GetMethodDeclaringClass);
  F(66, jv_GetMethodModifiers); F(68, jv_GetMaxLocals); F(69, jv_GetArgumentsSize);
  F(70, jv_GetLineNumberTable); F(71, jv_GetMethodLocation); F(72, jv_GetLocalVariableTable);
  F(73, jv_SetNativeMethodPrefix); F(74, jv_SetNativeMethodPrefixes); F(75, jv_GetBytecodes);
  F(76, jv_IsMethodNative); F(77, jv_IsMethodSynthetic); F(78, jv_GetLoadedClasses);
  F(79, jv_GetClassLoaderClasses); F(80, jv_PopFrame);
  F(81, jv_ForceEarlyReturn); F(82, jv_ForceEarlyReturn); F(83, jv_ForceEarlyReturn);
  F(84, jv_ForceEarlyReturn); F(85, jv_ForceEarlyReturn); F(86, jv_ForceEarlyReturn);
  F(87, jv_RedefineClasses); F(88, jv_GetVersionNumber); F(89, jv_GetCapabilities);
  F(90, jv_GetSourceDebugExtension); F(91, jv_IsMethodObsolete); F(92, jv_SuspendThreadList);
  F(93, jv_ResumeThreadList); F(94, jv_ModuleAdd); F(95, jv_ModuleAdd); F(96, jv_ModuleAdd);
  F(97, jv_ModuleAdd); F(98, jv_ModuleAdd); F(99, jv_IsModifiableModule);
  F(100, jv_GetAllStackTraces); F(101, jv_GetThreadListStackTraces);
  F(102, jv_GetThreadLocalStorage); F(103, jv_SetThreadLocalStorage); F(104, jv_GetStackTrace);
  F(106, jv_GetTag); F(107, jv_SetTag); F(108, jv_ForceGarbageCollection);
  F(110, jv_GetObjectsWithTags); F(114, jv_GetObjectsWithTags);
  F(118, jv_SuspendAllVirtualThreads); F(119, jv_ResumeAllVirtualThreads);
  F(120, jv_SetJNIFunctionTable); F(121, jv_GetJNIFunctionTable);
  F(122, jv_SetEventCallbacks); F(123, jv_GenerateEvents);
  F(124, jv_GetExtensionFunctions); F(125, jv_GetExtensionEvents);
  F(126, jv_SetExtensionEventCallback); F(127, jv_DisposeEnvironment); F(128, jv_GetErrorName);
  F(129, jv_GetJLocationFormat); F(130, jv_GetSystemProperties); F(131, jv_GetSystemProperty);
  F(132, jv_SetSystemProperty); F(133, jv_GetPhase);
  F(134, jv_GetTimerInfo); F(135, jv_GetTime); F(136, jv_GetTimerInfo); F(137, jv_GetTime);
  F(138, jv_GetTimerInfo); F(139, jv_GetTime); F(140, jv_GetPotentialCapabilities);
  F(142, jv_AddCapabilities); F(143, jv_RelinquishCapabilities);
  F(144, jv_GetAvailableProcessors); F(145, jv_GetClassVersionNumbers);
  F(146, jv_GetConstantPool); F(147, jv_GetEnvironmentLocalStorage);
  F(148, jv_SetEnvironmentLocalStorage); F(149, jv_AddToBootstrapClassLoaderSearch);
  F(150, jv_SetVerboseFlag); F(151, jv_AddToSystemClassLoaderSearch);
  F(152, jv_RetransformClasses); F(153, jv_GetOwnedMonitorStackDepthInfo);
  F(154, jv_GetObjectSize); F(155, jv_GetLocalInstance); F(156, jv_SetHeapSamplingInterval);
#undef F
  (void)i;
  g_bootstrap_state.functions = (const struct jvmtiInterface_1_ *)g_jvmti_funcs;
  g_bootstrap_state.magic = JVMTI_STATE_MAGIC;
}

__attribute__((constructor)) static void jv_ctor(void) { jv_init_table(); }

/* Called from JNI GetEnv for JVMTI versions. */
void *jc_jvmti_get_env_initialized(void) {
  jv_init_table();
  return jc_jvmti_get_env();
}
