/* Runtime class-file parser, dynamic class definition and bytecode
 * interpreter used for runtime-generated classes (Lookup.defineClass,
 * ClassLoader.defineClass, Unsafe.defineClass and JNI DefineClass). */
#include "jc.h"

#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JC_MAX_TRAMPOLINES 512
#define DYN_MAX_ARGS 16

extern void *jc_dyn_trampoline_at(int32_t slot);

typedef struct DynCp {
  uint8_t tag;
  uint8_t mhkind;
  uint16_t a, b;
  int32_t i32;
  int64_t i64;
  char *utf8;
  int32_t utf8len;
  int32_t resolved;
  int64_t cache;
} DynCp;

typedef struct DynExc {
  uint16_t start, end, handler;
  uint16_t catch_idx; /* 0 = catch all */
} DynExc;

typedef struct JcDynProgram JcDynProgram;

typedef struct DynRecvStat {
  jc_class *cls;
  const char *name;
  uint32_t count;
} DynRecvStat;

typedef struct DynSiteProf {
  uint32_t total;
  int32_t n;
  DynRecvStat top[4];
} DynSiteProf;

typedef struct JcDynMethod {
  jc_class *cls;
  const char *name;
  const char *desc;
  uint16_t access;
  uint16_t max_stack, max_locals;
  const uint8_t *code;
  int32_t code_len;
  DynExc *excs;
  int32_t exc_count;
#ifdef JC_DEBUG
  int32_t *line_bci;
  int32_t *line_num;
  int32_t line_count;
  int32_t _line_pad;
  int32_t *local_start;
  int32_t *local_len;
  int32_t *local_slot;
  const char **local_name;
  const char **local_desc;
  int32_t local_count;
  int32_t _local_pad;
#endif
  int32_t arg_count;  /* ABI arguments, receiver included */
  int32_t param_slots;
  int32_t slot;
  void *trampoline;
  void *lambda_site;
  uint16_t *exc_type_idxs;
  int32_t exc_type_count;
  struct JcDynClass *owner_info;
  JcDynProgram *tier_prog;
  uint32_t tier_ticks;
  uint32_t tier_calls;
  int32_t tier_compiling;
  int32_t tier_disabled;
  DynSiteProf *site_prof;
} JcDynMethod;

typedef struct JcDynField {
  const char *name;
  const char *desc;
  uint16_t access;
  int32_t offset;
  int64_t *static_slot;
  int64_t const_val;
  int32_t has_const;
  int32_t const_cp;
  int32_t is_static;
} JcDynField;

typedef struct DynBsm {
  uint16_t handle;
  uint16_t argc;
  uint16_t *args;
} DynBsm;

typedef struct DynInnerEntry {
  uint16_t inner, outer, inner_name, access;
} DynInnerEntry;

typedef struct JcDynClass {
  jc_class *cls;
  int64_t loader;
  DynCp *cp;
  int32_t cp_count;
  JcDynMethod *methods;
  int32_t method_count;
  JcDynField *fields;
  int32_t field_count;
  DynBsm *bsms;
  int32_t bsm_count;
  jc_reflect_method *r_methods;
  int32_t r_method_count;
  jc_reflect_field *r_fields;
  int32_t r_field_count;
  jc_reflect_class r_class;
  const char **v_names;
  const char **v_descs;
  int32_t v_count;
  const char *source_file;
  int32_t is_interface;
  int32_t is_hidden;
  int32_t hidden_strong;
  int64_t class_data;
  const char *hidden_display;
  DynInnerEntry *inners;
  int32_t inner_count;
  uint16_t *nest_member_idxs;
  int32_t nest_member_count;
  const char *nest_host;
  const char *enclosing_class;
  const char *enclosing_method;
  const char *enclosing_desc;
  int32_t has_enclosing_method;
  int32_t published;
  int32_t aot_overlay;
  const uint8_t *orig_bytes;
  int32_t orig_len;
  int32_t _orig_pad;
  struct JcDynClass *next;
} JcDynClass;

typedef struct DynVTableMeta {
  jc_class *cls;
  int32_t len;
  const char *const *names;
  const char *const *descs;
} DynVTableMeta;

typedef struct DynLambdaSite {
  jc_class *cls;
  JcDynMethod *method;
  int32_t impl_kind;
  jc_class *impl_owner;
  const char *impl_name;
  const char *impl_desc;
  int32_t cap_count;
  char cap_kinds[DYN_MAX_ARGS];
  int32_t has_ret;
  char ret_kind;
} DynLambdaSite;

typedef struct DynLambdaInstance {
  DynLambdaSite *site;
  int64_t captures[DYN_MAX_ARGS];
} DynLambdaInstance;

static int64_t g_lambda_class_seq;
static int64_t g_hidden_class_seq;

static JcDynClass *g_dyn;
/* Original AOT class-file bytes emitted for instrumentation support. */
static const jc_aot_class_bytes *g_aot_classes;
static int32_t g_aot_class_count;
int32_t jc_aot_redef_active = 0;
/* All defined dynamic classes (including per-loader ones) for tier profile
   persistence. Stored as raw addresses in malloc memory so the registry does
   not keep loader-owned metadata alive for GC. */
static uintptr_t *g_dyn_profile_classes;
static int32_t g_dyn_profile_count;
static int32_t g_dyn_profile_cap;
static pthread_mutex_t g_dyn_mu = PTHREAD_MUTEX_INITIALIZER;
static DynVTableMeta *g_vmeta;
static int32_t g_vmeta_count;

static void dyn_profile_track_locked(JcDynClass *dc) {
  if (dc == NULL) return;
  if (g_dyn_profile_count == g_dyn_profile_cap) {
    int32_t nc = g_dyn_profile_cap == 0 ? 16 : g_dyn_profile_cap * 2;
    uintptr_t *na = (uintptr_t *)realloc(g_dyn_profile_classes,
                                         sizeof(uintptr_t) * (size_t)nc);
    if (na == NULL) return;
    g_dyn_profile_classes = na;
    g_dyn_profile_cap = nc;
  }
  g_dyn_profile_classes[g_dyn_profile_count++] = (uintptr_t)dc;
}

static void dyn_profile_untrack_locked(JcDynClass *dc) {
  if (dc == NULL) return;
  for (int32_t i = 0; i < g_dyn_profile_count; i++) {
    if (g_dyn_profile_classes[i] == (uintptr_t)dc) {
      g_dyn_profile_classes[i] = g_dyn_profile_classes[--g_dyn_profile_count];
      return;
    }
  }
}

static void dyn_global_untrack_locked(JcDynClass *dc) {
  JcDynClass **pp = &g_dyn;
  while (*pp != NULL) {
    if (*pp == dc) {
      *pp = dc->next;
      dc->next = NULL;
      return;
    }
    pp = &(*pp)->next;
  }
}
/* Slot table lives in non-scanned memory so dead loader classes do not become
   GC roots through their trampoline entries. Methods stay alive via their
   defining class metadata while the class is reachable. */
static JcDynMethod **g_slot_methods;
static int32_t g_next_slot;

static JcDynMethod **dyn_slot_table(void) {
  JcDynMethod **table = __atomic_load_n(&g_slot_methods, __ATOMIC_ACQUIRE);
  if (table != NULL) return table;
  static pthread_mutex_t init_mu = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&init_mu);
  table = g_slot_methods;
  if (table == NULL) {
    table = (JcDynMethod **)GC_MALLOC_ATOMIC(sizeof(JcDynMethod *) * JC_MAX_TRAMPOLINES);
    __atomic_store_n(&g_slot_methods, table, __ATOMIC_RELEASE);
  }
  pthread_mutex_unlock(&init_mu);
  return table;
}

typedef struct DynProfEntry {
  char *cls;
  char *name;
  char *desc;
  char *recv;
  int32_t pc;
  uint32_t count;
} DynProfEntry;

static pthread_mutex_t g_tier_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_prof_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t g_tier_once = PTHREAD_ONCE_INIT;
static int g_tier_enabled = 1;
static int g_tier_threshold = 256;
static int g_tier_stats = 0;
static char *g_tier_prof_in_path;
static char *g_tier_prof_out_path;
static DynProfEntry *g_prof_entries;
static int32_t g_prof_entry_count;
static int32_t g_prof_entry_cap;
static unsigned long long g_tier_recompiled;
static unsigned long long g_tier_interpreted;
static unsigned long long g_tier_specialized;

static void dyn_tier_atexit(void);
static void dyn_tier_init_once(void);

static void dyn_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void dyn_format_error(const char *msg) {
  dyn_throw("java/lang/ClassFormatError", msg);
}

static char *dyn_strdup_n(const char *s, int32_t n) {
  char *out = (char *)GC_MALLOC((size_t)n + 1);
  if (n > 0) memcpy(out, s, (size_t)n);
  out[n] = '\0';
  return out;
}

static char *dyn_strdup(const char *s) {
  if (s == NULL) return NULL;
  return dyn_strdup_n(s, (int32_t)strlen(s));
}

static char *dyn_dotted(const char *s) {
  if (s == NULL) return dyn_strdup("");
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i <= n; i++) out[i] = s[i] == '/' ? '.' : s[i];
  return out;
}

static int dyn_same_package(const char *a, const char *b) {
  if (a == NULL || b == NULL) return 0;
  const char *sa = strrchr(a, '/');
  const char *sb = strrchr(b, '/');
  size_t la = sa != NULL ? (size_t)(sa - a) : 0;
  size_t lb = sb != NULL ? (size_t)(sb - b) : 0;
  if (la != lb) return 0;
  return la == 0 || memcmp(a, b, la) == 0;
}

static int64_t dyn_str(const char *s) {
  return (int64_t)(intptr_t)jc_string_from_utf8(s != NULL ? s : "",
                                                (int32_t)strlen(s != NULL ? s : ""));
}

static JcDynClass *dyn_info_for(jc_class *k) {
  if (k == NULL) return NULL;
  if (k->meta != NULL && k->meta->dyn_info != NULL)
    return (JcDynClass *)k->meta->dyn_info;
  if (__atomic_load_n((void **)&g_dyn, __ATOMIC_ACQUIRE) == NULL) return NULL;
  pthread_mutex_lock(&g_dyn_mu);
  JcDynClass *found = NULL;
  for (JcDynClass *d = g_dyn; d != NULL; d = d->next) {
    if (d->cls == k) { found = d; break; }
  }
  pthread_mutex_unlock(&g_dyn_mu);
  return found;
}

void jc_register_aot_class_bytes(const jc_aot_class_bytes *classes, int32_t count) {
  g_aot_classes = classes;
  g_aot_class_count = count > 0 ? count : 0;
}

static const jc_aot_class_bytes *aot_find_class_bytes(jc_class *k) {
  if (k == NULL || g_aot_classes == NULL) return NULL;
  jc_class *canon = jc_class_canonical(k);
  for (int32_t i = 0; i < g_aot_class_count; i++) {
    const jc_aot_class_bytes *e = &g_aot_classes[i];
    if (e->cls == k || (canon != NULL && e->cls == canon))
      return e;
  }
  return NULL;
}

int32_t jc_aot_class_has_bytes(jc_class *k) {
  if (k == NULL || k->kind == JC_KIND_ARRAY || k->kind == JC_KIND_PRIMITIVE) return 0;
  const jc_aot_class_bytes *e = aot_find_class_bytes(k);
  return e != NULL && e->bytes != NULL && e->len > 0;
}

int32_t jc_aot_original_bytes(jc_class *k, const uint8_t **out, int32_t *len) {
  if (!jc_aot_class_has_bytes(k)) return 0;
  const jc_aot_class_bytes *e = aot_find_class_bytes(k);
  if (out != NULL) *out = e->bytes;
  if (len != NULL) *len = e->len;
  return 1;
}

int32_t jc_aot_is_overlay(jc_class *k) {
  JcDynClass *info = dyn_info_for(k);
  return info != NULL && info->aot_overlay != 0;
}

int32_t jc_dynamic_is_class(jc_class *k) {
  if (k == NULL) return 0;
  if (k->meta != NULL && k->meta->dyn_info != NULL &&
      ((JcDynClass *)k->meta->dyn_info)->published)
    return 1;
  if (__atomic_load_n((void **)&g_dyn, __ATOMIC_ACQUIRE) == NULL) return 0;
  pthread_mutex_lock(&g_dyn_mu);
  int32_t found = 0;
  for (JcDynClass *d = g_dyn; d != NULL; d = d->next) {
    if (d->cls == k) { found = 1; break; }
  }
  pthread_mutex_unlock(&g_dyn_mu);
  return found;
}

int32_t jc_dynamic_is_class_ptr(int64_t p) {
  if (p == 0) return 0;
  /* Called on arbitrary reference values by jc_is_class_ptr, so never
     dereference p as a jc_class here; scan the global dynamic registry. */
  if (__atomic_load_n((void **)&g_dyn, __ATOMIC_ACQUIRE) == NULL) return 0;
  pthread_mutex_lock(&g_dyn_mu);
  int32_t found = 0;
  for (JcDynClass *d = g_dyn; d != NULL; d = d->next) {
    if ((int64_t)(intptr_t)d->cls == p) { found = 1; break; }
  }
  pthread_mutex_unlock(&g_dyn_mu);
  return found;
}

static int32_t dyn_loader_is_global(int64_t loader) {
  if (loader == 0) return 1;
  return loader == jc_classloader_system_loader();
}

jc_class *jc_dynamic_class_for_name(const char *name) {
  if (name == NULL) return NULL;
  if (__atomic_load_n((void **)&g_dyn, __ATOMIC_ACQUIRE) == NULL) return NULL;
  pthread_mutex_lock(&g_dyn_mu);
  jc_class *found = NULL;
  for (JcDynClass *d = g_dyn; d != NULL; d = d->next) {
    if (!d->is_hidden && d->cls != NULL && d->cls->name != NULL &&
        strcmp(d->cls->name, name) == 0 && dyn_loader_is_global(d->loader)) {
      found = d->cls;
      break;
    }
  }
  pthread_mutex_unlock(&g_dyn_mu);
  return found;
}

const jc_reflect_class *jc_dynamic_reflect_meta(jc_class *k) {
  JcDynClass *info = dyn_info_for(k);
  if (info == NULL) return NULL;
  return &info->r_class;
}

int32_t jc_dynamic_is_hidden(const jc_class *k) {
  JcDynClass *info = dyn_info_for((jc_class *)k);
  return info != NULL && info->is_hidden != 0;
}

const char *jc_dynamic_hidden_display_name(const jc_class *k) {
  JcDynClass *info = dyn_info_for((jc_class *)k);
  return info != NULL && info->is_hidden ? info->hidden_display : NULL;
}

int64_t jc_dynamic_class_data(const jc_class *k) {
  JcDynClass *info = dyn_info_for((jc_class *)k);
  return info != NULL && info->is_hidden ? info->class_data : 0;
}

void jc_register_vtable_meta(const jc_vtable_meta *classes, int32_t count) {
  if (classes == NULL || count <= 0) return;
  DynVTableMeta *arr = (DynVTableMeta *)GC_MALLOC(sizeof(DynVTableMeta) * (size_t)count);
  for (int32_t i = 0; i < count; i++) {
    arr[i].cls = classes[i].cls;
    arr[i].len = classes[i].len;
    arr[i].names = classes[i].names;
    arr[i].descs = classes[i].descs;
  }
  g_vmeta = arr;
  g_vmeta_count = count;
}

static DynVTableMeta *dyn_vmeta_for(jc_class *k) {
  for (int32_t i = 0; i < g_vmeta_count; i++) {
    if (g_vmeta[i].cls == k) return &g_vmeta[i];
  }
  return NULL;
}

static int32_t dyn_vtable_slot_info(jc_class *k, int32_t slot, const char **name,
                                    const char **desc) {
  *name = NULL;
  *desc = NULL;
  if (k == NULL || slot < 0) return 0;
  JcDynClass *info = dyn_info_for(k);
  if (info != NULL) {
    if (slot < info->v_count) {
      *name = info->v_names[slot];
      *desc = info->v_descs[slot];
      return *name != NULL;
    }
    return 0;
  }
  DynVTableMeta *vm = dyn_vmeta_for(k);
  if (vm == NULL) {
    jc_class *canon = jc_class_canonical(k);
    if (canon != k) vm = dyn_vmeta_for(canon);
  }
  if (vm != NULL && slot < vm->len && vm->names != NULL) {
    *name = vm->names[slot];
    if (vm->descs != NULL) *desc = vm->descs[slot];
    return *name != NULL;
  }
  if (strcmp(k->name, "java/lang/Object") == 0 && slot == 0) {
    *name = "toString";
    *desc = "()Ljava/lang/String;";
    return 1;
  }
  return 0;
}

/* ------------------------------------------------------------- reader */

typedef struct DynReader {
  const uint8_t *p;
  int32_t len;
  int32_t pos;
} DynReader;

static uint8_t rd1(DynReader *r) {
  if (r->pos + 1 > r->len) dyn_format_error("Truncated class file");
  return r->p[r->pos++];
}
static uint16_t rd2(DynReader *r) {
  if (r->pos + 2 > r->len) dyn_format_error("Truncated class file");
  uint16_t v = (uint16_t)((r->p[r->pos] << 8) | r->p[r->pos + 1]);
  r->pos += 2;
  return v;
}
static uint32_t rd4(DynReader *r) {
  if (r->pos + 4 > r->len) dyn_format_error("Truncated class file");
  uint32_t v = ((uint32_t)r->p[r->pos] << 24) | ((uint32_t)r->p[r->pos + 1] << 16) |
               ((uint32_t)r->p[r->pos + 2] << 8) | (uint32_t)r->p[r->pos + 3];
  r->pos += 4;
  return v;
}
static void rd_skip(DynReader *r, int32_t n) {
  if (n < 0 || r->pos + n > r->len) dyn_format_error("Truncated class file");
  r->pos += n;
}

/* ------------------------------------------------------------- parser */

static const char *cp_utf8(JcDynClass *dc, uint16_t idx) {
  if (idx == 0 || idx >= dc->cp_count || dc->cp[idx].tag != 1)
    dyn_format_error("Invalid constant pool UTF8 reference");
  return dc->cp[idx].utf8;
}

static const char *cp_class_name(JcDynClass *dc, uint16_t idx) {
  if (idx == 0 || idx >= dc->cp_count || dc->cp[idx].tag != 7)
    dyn_format_error("Invalid constant pool Class reference");
  return cp_utf8(dc, dc->cp[idx].a);
}

static const char *cp_utf8_cstr(JcDynClass *dc, uint16_t idx) {
  return cp_utf8(dc, idx);
}

static void cp_member(JcDynClass *dc, uint16_t idx, const char **owner,
                      const char **name, const char **desc) {
  if (idx == 0 || idx >= dc->cp_count) dyn_format_error("Invalid member reference");
  DynCp *e = &dc->cp[idx];
  if (e->tag != 9 && e->tag != 10 && e->tag != 11)
    dyn_format_error("Invalid member reference tag");
  *owner = cp_class_name(dc, e->a);
  if (e->b == 0 || e->b >= dc->cp_count || dc->cp[e->b].tag != 12)
    dyn_format_error("Invalid NameAndType reference");
  *name = cp_utf8(dc, dc->cp[e->b].a);
  *desc = cp_utf8(dc, dc->cp[e->b].b);
}

static const char *name_and_type(JcDynClass *dc, uint16_t idx,
                                 const char **name, const char **desc) {
  if (idx == 0 || idx >= dc->cp_count || dc->cp[idx].tag != 12)
    dyn_format_error("Invalid NameAndType reference");
  *name = cp_utf8(dc, dc->cp[idx].a);
  *desc = cp_utf8(dc, dc->cp[idx].b);
  return *desc;
}

/* Parse a method descriptor into one char per parameter: primitive letter or
 * 'L' for any reference/array. Returns the return descriptor char. */
static char dyn_desc_params(const char *desc, char *out, int32_t max, int32_t *count) {
  int32_t n = 0;
  if (desc == NULL || desc[0] != '(') return 'V';
  const char *p = desc + 1;
  while (*p != '\0' && *p != ')') {
    char k = *p;
    if (k == '[') {
      while (*p == '[') p++;
      if (*p == 'L') {
        while (*p != '\0' && *p != ';') p++;
        if (*p == ';') p++;
      } else if (*p != '\0') {
        p++;
      }
      k = 'L';
    } else if (k == 'L') {
      p++;
      while (*p != '\0' && *p != ';') p++;
      if (*p == ';') p++;
      k = 'L';
    } else if (k != '\0') {
      p++;
    } else {
      break;
    }
    if (n < max) out[n] = k;
    n++;
  }
  if (count) *count = n;
  if (*p == ')') p++;
  return *p != '\0' ? *p : 'V';
}

static int32_t desc_abi_args(const char *desc, int32_t is_static, int32_t *param_slots) {
  char kinds[64];
  int32_t n = 0;
  dyn_desc_params(desc, kinds, 64, &n);
  int32_t slots = is_static ? 0 : 1;
  for (int32_t i = 0; i < n; i++) {
    slots += (kinds[i] == 'J' || kinds[i] == 'D') ? 2 : 1;
  }
  if (param_slots) *param_slots = slots;
  return n + (is_static ? 0 : 1);
}

static void skip_attributes(DynReader *r) {
  uint16_t count = rd2(r);
  for (uint16_t i = 0; i < count; i++) {
    rd2(r); /* name */
    uint32_t len = rd4(r);
    if (len > 0x7fffffff) dyn_format_error("Invalid attribute length");
    rd_skip(r, (int32_t)len);
  }
}

static void parse_code_attr(JcDynClass *dc, JcDynMethod *m, DynReader *r, uint32_t len) {
  int32_t end = r->pos + (int32_t)len;
  if (end > r->len) dyn_format_error("Truncated Code attribute");
  m->max_stack = rd2(r);
  m->max_locals = rd2(r);
  uint32_t clen = rd4(r);
  if (clen > (uint32_t)(end - r->pos)) dyn_format_error("Truncated bytecode");
  m->code = r->p + r->pos;
  m->code_len = (int32_t)clen;
  if (m->code_len > 0) {
    m->site_prof = (DynSiteProf *)GC_MALLOC(sizeof(DynSiteProf) * (size_t)m->code_len);
    memset(m->site_prof, 0, sizeof(DynSiteProf) * (size_t)m->code_len);
  }
  rd_skip(r, (int32_t)clen);
  uint16_t exc_count = rd2(r);
  m->exc_count = exc_count;
  if (exc_count > 0) {
    m->excs = (DynExc *)GC_MALLOC(sizeof(DynExc) * exc_count);
    for (uint16_t i = 0; i < exc_count; i++) {
      m->excs[i].start = rd2(r);
      m->excs[i].end = rd2(r);
      m->excs[i].handler = rd2(r);
      m->excs[i].catch_idx = rd2(r);
    }
  }
  uint16_t acount = rd2(r);
#ifdef JC_DEBUG
  for (uint16_t i = 0; i < acount; i++) {
    const char *aname = cp_utf8(dc, rd2(r));
    uint32_t alen = rd4(r);
    if (alen > (uint32_t)(end - r->pos)) dyn_format_error("Truncated Code attribute");
    int32_t astart = r->pos;
    if (strcmp(aname, "LineNumberTable") == 0 && alen >= 2) {
      uint16_t n = rd2(r);
      m->line_count = n;
      if (n > 0) {
        m->line_bci = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        m->line_num = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        for (uint16_t j = 0; j < n; j++) {
          m->line_bci[j] = rd2(r);
          m->line_num[j] = rd2(r);
        }
      }
    } else if (strcmp(aname, "LocalVariableTable") == 0 && alen >= 2) {
      uint16_t n = rd2(r);
      m->local_count = n;
      if (n > 0) {
        m->local_start = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        m->local_len = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        m->local_slot = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        m->local_name = (const char **)GC_MALLOC(sizeof(const char *) * (size_t)n);
        m->local_desc = (const char **)GC_MALLOC(sizeof(const char *) * (size_t)n);
        for (uint16_t j = 0; j < n; j++) {
          m->local_start[j] = rd2(r);
          m->local_len[j] = rd2(r);
          m->local_name[j] = cp_utf8(dc, rd2(r));
          m->local_desc[j] = cp_utf8(dc, rd2(r));
          rd2(r); /* generic LocalVariableTypeTable is separate */
          m->local_slot[j] = rd2(r);
        }
      }
    }
    if (r->pos != astart + (int32_t)alen) r->pos = astart + (int32_t)alen;
  }
#else
  for (uint16_t i = 0; i < acount; i++) {
    rd2(r);
    uint32_t alen = rd4(r);
    if (alen > (uint32_t)(end - r->pos)) dyn_format_error("Truncated Code attribute");
    rd_skip(r, (int32_t)alen);
  }
#endif
  if (r->pos != end) dyn_format_error("Malformed Code attribute");
#ifndef JC_DEBUG
  (void)dc;
#endif
}

static JcDynClass *parse_class_bytes(const uint8_t *raw, int32_t len) {
  JcDynClass *dc = (JcDynClass *)GC_MALLOC(sizeof(JcDynClass));
  memset(dc, 0, sizeof *dc);
  DynReader r = {raw, len, 0};
  uint32_t magic = rd4(&r);
  if (magic != 0xCAFEBABEu) dyn_format_error("Incompatible magic value");
  uint16_t minor = rd2(&r);
  uint16_t major = rd2(&r);
  if (major < 45 || major > 69) dyn_format_error("Unsupported class file version");
  if (major >= 56 && minor != 0 && minor != 0xFFFF)
    dyn_format_error("Unsupported class file minor version");
  uint16_t cp_count = rd2(&r);
  if (cp_count == 0) dyn_format_error("Invalid constant pool count");
  dc->cp_count = cp_count;
  dc->cp = (DynCp *)GC_MALLOC(sizeof(DynCp) * cp_count);
  memset(dc->cp, 0, sizeof(DynCp) * cp_count);
  for (uint16_t i = 1; i < cp_count; i++) {
    uint8_t tag = rd1(&r);
    DynCp *e = &dc->cp[i];
    e->tag = tag;
    switch (tag) {
      case 1: {
        uint16_t n = rd2(&r);
        if (r.pos + n > r.len) dyn_format_error("Truncated UTF8 constant");
        e->utf8 = dyn_strdup_n((const char *)r.p + r.pos, n);
        e->utf8len = n;
        r.pos += n;
        break;
      }
      case 3: e->i32 = (int32_t)rd4(&r); break;
      case 4: e->i32 = (int32_t)rd4(&r); break;
      case 5:
      case 6: {
        uint32_t hi = rd4(&r), lo = rd4(&r);
        e->i64 = (int64_t)(((uint64_t)hi << 32) | lo);
        if (i + 1 < cp_count) {
          i++;
          dc->cp[i].tag = 0;
        }
        break;
      }
      case 7: e->a = rd2(&r); break;
      case 8: e->a = rd2(&r); break;
      case 9: case 10: case 11: case 12:
        e->a = rd2(&r); e->b = rd2(&r); break;
      case 15: e->mhkind = rd1(&r); e->b = rd2(&r); e->a = e->mhkind; break;
      case 16: e->a = rd2(&r); break;
      case 17: case 18: e->a = rd2(&r); e->b = rd2(&r); break;
      case 19: case 20: e->a = rd2(&r); break;
      default: dyn_format_error("Unknown constant pool tag");
    }
  }
  uint16_t access = rd2(&r);
  uint16_t this_class = rd2(&r);
  uint16_t super_class = rd2(&r);
  if (this_class == 0 || this_class >= cp_count || dc->cp[this_class].tag != 7)
    dyn_format_error("Invalid this_class");
  dc->is_interface = (access & 0x0200) != 0;
  uint16_t iface_count = rd2(&r);
  uint16_t *iface_idxs = NULL;
  if (iface_count > 0) {
    iface_idxs = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * iface_count);
    for (uint16_t i = 0; i < iface_count; i++) iface_idxs[i] = rd2(&r);
  }
  uint16_t field_count = rd2(&r);
  dc->field_count = field_count;
  dc->fields = (JcDynField *)GC_MALLOC(sizeof(JcDynField) * (field_count ? field_count : 1));
  memset(dc->fields, 0, sizeof(JcDynField) * (field_count ? field_count : 1));
  for (uint16_t i = 0; i < field_count; i++) {
    JcDynField *f = &dc->fields[i];
    f->access = rd2(&r);
    f->name = cp_utf8(&(JcDynClass){.cp = dc->cp, .cp_count = dc->cp_count}, rd2(&r));
    uint16_t didx = rd2(&r);
    f->desc = cp_utf8(&(JcDynClass){.cp = dc->cp, .cp_count = dc->cp_count}, didx);
    f->is_static = (f->access & 0x0008) != 0;
    uint16_t acount = rd2(&r);
    for (uint16_t j = 0; j < acount; j++) {
      const char *aname = cp_utf8(&(JcDynClass){.cp = dc->cp, .cp_count = dc->cp_count}, rd2(&r));
      uint32_t alen = rd4(&r);
      if (alen > (uint32_t)(r.len - r.pos)) dyn_format_error("Truncated field attribute");
      int32_t start = r.pos;
      if (strcmp(aname, "ConstantValue") == 0 && alen == 2) {
        f->const_cp = rd2(&r);
        f->has_const = 1;
      } else {
        rd_skip(&r, (int32_t)alen);
      }
      if (r.pos != start + (int32_t)alen) r.pos = start + (int32_t)alen;
    }
  }
  uint16_t method_count = rd2(&r);
  dc->method_count = method_count;
  dc->methods = (JcDynMethod *)GC_MALLOC(sizeof(JcDynMethod) * (method_count ? method_count : 1));
  memset(dc->methods, 0, sizeof(JcDynMethod) * (method_count ? method_count : 1));
  for (uint16_t i = 0; i < method_count; i++) {
    JcDynMethod *m = &dc->methods[i];
    m->access = rd2(&r);
    m->name = cp_utf8(dc, rd2(&r));
    m->desc = cp_utf8(dc, rd2(&r));
    m->slot = -1;
    m->arg_count = desc_abi_args(m->desc, (m->access & 0x0008) != 0, &m->param_slots);
    uint16_t acount = rd2(&r);
    for (uint16_t j = 0; j < acount; j++) {
      const char *aname = cp_utf8(dc, rd2(&r));
      uint32_t alen = rd4(&r);
      if (alen > (uint32_t)(r.len - r.pos)) dyn_format_error("Truncated method attribute");
      int32_t start = r.pos;
      if (strcmp(aname, "Code") == 0) parse_code_attr(dc, m, &r, alen);
      else if (strcmp(aname, "Exceptions") == 0 && alen >= 2) {
        uint16_t n = rd2(&r);
        if (n > 0) {
          m->exc_type_idxs = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * n);
          m->exc_type_count = n;
          for (uint16_t k = 0; k < n; k++) m->exc_type_idxs[k] = rd2(&r);
        }
      }
      else rd_skip(&r, (int32_t)alen);
      if (r.pos != start + (int32_t)alen) r.pos = start + (int32_t)alen;
    }
  }
  uint16_t acount = rd2(&r);
  for (uint16_t i = 0; i < acount; i++) {
    const char *aname = cp_utf8(dc, rd2(&r));
    uint32_t alen = rd4(&r);
    if (alen > (uint32_t)(r.len - r.pos)) dyn_format_error("Truncated class attribute");
    int32_t start = r.pos;
    if (strcmp(aname, "InnerClasses") == 0) {
      uint16_t ic = rd2(&r);
      dc->inner_count = ic;
      if (ic > 0) {
        dc->inners = (DynInnerEntry *)GC_MALLOC(sizeof(DynInnerEntry) * ic);
        for (uint16_t j = 0; j < ic; j++) {
          dc->inners[j].inner = rd2(&r);
          dc->inners[j].outer = rd2(&r);
          dc->inners[j].inner_name = rd2(&r);
          dc->inners[j].access = rd2(&r);
        }
      }
    } else if (strcmp(aname, "EnclosingMethod") == 0 && alen == 4) {
      uint16_t ci = rd2(&r);
      uint16_t mi = rd2(&r);
      dc->has_enclosing_method = 1;
      dc->enclosing_class = cp_class_name(dc, ci);
      if (mi != 0 && mi < cp_count && dc->cp[mi].tag == 12) {
        dc->enclosing_method = cp_utf8(dc, dc->cp[mi].a);
        dc->enclosing_desc = cp_utf8(dc, dc->cp[mi].b);
      }
    } else if (strcmp(aname, "NestHost") == 0 && alen == 2) {
      dc->nest_host = cp_class_name(dc, rd2(&r));
    } else if (strcmp(aname, "NestMembers") == 0) {
      uint16_t n = rd2(&r);
      dc->nest_member_count = n;
      if (n > 0) {
        dc->nest_member_idxs = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * n);
        for (uint16_t j = 0; j < n; j++) dc->nest_member_idxs[j] = rd2(&r);
      }
    } else if (strcmp(aname, "BootstrapMethods") == 0) {
      uint16_t bc = rd2(&r);
      dc->bsm_count = bc;
      dc->bsms = (DynBsm *)GC_MALLOC(sizeof(DynBsm) * (bc ? bc : 1));
      for (uint16_t j = 0; j < bc; j++) {
        dc->bsms[j].handle = rd2(&r);
        uint16_t n = rd2(&r);
        dc->bsms[j].argc = n;
        if (n > 0) {
          dc->bsms[j].args = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * n);
          for (uint16_t k = 0; k < n; k++) dc->bsms[j].args[k] = rd2(&r);
        }
      }
    } else if (strcmp(aname, "SourceFile") == 0 && alen == 2) {
      dc->source_file = cp_utf8(dc, rd2(&r));
    } else {
      rd_skip(&r, (int32_t)alen);
    }
    if (r.pos != start + (int32_t)alen) r.pos = start + (int32_t)alen;
  }
  if (r.pos != r.len) dyn_format_error("Extra bytes at end of class file");
  /* Attach parsed metadata needed by construction through temporary fields
   * stored in the first method/field? We stash indices in cp entry zero. */
  dc->loader = 0;
  dc->cp[0].i32 = (int32_t)this_class;
  dc->cp[0].i64 = ((int64_t)super_class << 16) | iface_count;
  dc->cp[0].cache = (int64_t)(intptr_t)iface_idxs;
  dc->source_file = dc->source_file;
  (void)minor;
  dc->cp[0].b = (uint16_t)access;
  return dc;
}

/* ------------------------------------------------------- class helpers */

static jc_class *dyn_get_array_class(int64_t loader, const char *desc);

static jc_class *dyn_resolve_class_loader(int64_t loader, const char *name) {
  if (name == NULL || name[0] == '\0') dyn_format_error("Empty class name");
  if (name[0] == '[') return dyn_get_array_class(loader, name);
  if (loader != 0) {
    jc_class *k = jc_classloader_find_loaded_by_name(loader, name);
    if (k != NULL) return k;
    if (strncmp(name, "java/", 5) == 0 || strncmp(name, "javax/", 6) == 0 ||
        strncmp(name, "jdk/", 4) == 0 || strncmp(name, "sun/", 4) == 0 ||
        strncmp(name, "com/sun/", 8) == 0) {
      k = jc_class_for_name(name);
      if (k != NULL) return k;
    }
    if (dyn_loader_is_global(loader)) {
      k = jc_class_for_name(name);
      if (k != NULL) return k;
    }
    char dotted[512];
    size_t n = strlen(name);
    if (n >= sizeof dotted) n = sizeof dotted - 1;
    for (size_t i = 0; i < n; i++) dotted[i] = name[i] == '/' ? '.' : name[i];
    dotted[n] = '\0';
    int64_t loaded = jc_try_call2((void *)jc_classloader_v_loadClass, loader,
                                  dyn_str(dotted));
    if (loaded != 0) {
      jc_class *lk = (jc_class *)(intptr_t)loaded;
      if (lk != NULL && lk->name != NULL && strcmp(lk->name, name) == 0) return lk;
    }
  } else {
    jc_class *k = jc_class_for_name(name);
    if (k != NULL) return k;
  }
  /* Compiled classes in the native image remain a fallback when the defining
     loader does not provide its own definition. */
  jc_class *k = jc_class_for_name(name);
  if (k != NULL) return k;
  if (strncmp(name, "java/", 5) == 0 || strncmp(name, "javax/", 6) == 0 ||
      strncmp(name, "jdk/", 4) == 0 || strncmp(name, "sun/", 4) == 0) {
    /* JDK types that were not referenced by the compiled closure can still be
       named by runtime-generated bytecode. Create an identity stub so casts,
       instanceof and builtin method dispatch by owner name keep working. */
    JcDynClass *info = (JcDynClass *)GC_MALLOC(sizeof(JcDynClass));
    memset(info, 0, sizeof *info);
    jc_class *stub = (jc_class *)GC_MALLOC(sizeof(jc_class));
    memset(stub, 0, sizeof *stub);
    jc_class_ptr_register(stub);
    stub->name = dyn_strdup(name);
    stub->super = jc_class_for_name("java/lang/Object");
    stub->kind = 0;
    stub->size = 16;
    stub->access_flags = 0x0001 | 0x0200 | 0x0400; /* public interface abstract */
    info->cls = stub;
    info->r_class.cls = stub;
    pthread_mutex_lock(&g_dyn_mu);
    jc_class *found = NULL;
    for (JcDynClass *d = g_dyn; d != NULL; d = d->next) {
      if (d->cls != NULL && d->cls->name != NULL && strcmp(d->cls->name, name) == 0) {
        found = d->cls;
        break;
      }
    }
    if (found == NULL) {
      info->next = g_dyn;
      g_dyn = info;
    }
    pthread_mutex_unlock(&g_dyn_mu);
    return found != NULL ? found : stub;
  }
  char msg[768];
  snprintf(msg, sizeof msg, "%s", name);
  dyn_throw("java/lang/NoClassDefFoundError", msg);
  return NULL;
}

static jc_class *dyn_resolve_class_name(JcDynClass *dc, const char *name) {
  if (dc != NULL && dc->is_hidden && dc->cls != NULL && dc->cls->name != NULL &&
      strcmp(name, dc->cls->name) == 0)
    return dc->cls;
  return dyn_resolve_class_loader(dc != NULL ? dc->loader : 0, name);
}

static pthread_mutex_t g_dyn_array_mu = PTHREAD_MUTEX_INITIALIZER;

static jc_class *dyn_make_array_class(int64_t loader, const char *desc, jc_class *comp) {
  jc_class *k = (jc_class *)GC_MALLOC(sizeof(jc_class));
  memset(k, 0, sizeof *k);
  jc_class_ptr_register(k);
  k->name = dyn_strdup(desc);
  k->super = jc_class_for_name("java/lang/Object");
  k->kind = JC_KIND_ARRAY;
  k->size = (int32_t)sizeof(jc_array);
  k->component = comp;
  k->access_flags = 0x0011 | 0x0400; /* public final abstract */
  if (loader == 0 || dyn_loader_is_global(loader)) {
    JcDynClass *info = (JcDynClass *)GC_MALLOC(sizeof(JcDynClass));
    memset(info, 0, sizeof *info);
    info->cls = k;
    info->loader = loader;
    info->r_class.cls = k;
    pthread_mutex_lock(&g_dyn_mu);
    info->next = g_dyn;
    g_dyn = info;
    pthread_mutex_unlock(&g_dyn_mu);
  } else {
    jc_class_register_runtime(k, loader);
  }
  return k;
}

static jc_class *dyn_get_array_class(int64_t loader, const char *desc) {
  if (desc == NULL || desc[0] != '[') return NULL;
  jc_class *existing = NULL;
  if (loader == 0 || dyn_loader_is_global(loader)) {
    existing = jc_class_for_name(desc);
    if (existing != NULL) return existing;
  } else {
    existing = jc_class_lookup_runtime(loader, desc);
    if (existing != NULL) return existing;
    existing = jc_classloader_find_loaded_by_name(loader, desc);
    if (existing != NULL) return existing;
  }
  jc_class *comp = NULL;
  const char *cd = desc + 1;
  if (cd[0] == '[') {
    comp = dyn_get_array_class(loader, cd);
  } else if (cd[0] == 'L') {
    const char *end = strchr(cd, ';');
    if (end == NULL) dyn_format_error("Bad array descriptor");
    char name[512];
    size_t n = (size_t)(end - cd - 1);
    if (n >= sizeof name) n = sizeof name - 1;
    memcpy(name, cd + 1, n);
    name[n] = '\0';
    comp = dyn_resolve_class_loader(loader, name);
  } else {
    switch (cd[0]) {
      case 'Z': comp = jc_class_for_name("boolean"); break;
      case 'B': comp = jc_class_for_name("byte"); break;
      case 'C': comp = jc_class_for_name("char"); break;
      case 'S': comp = jc_class_for_name("short"); break;
      case 'I': comp = jc_class_for_name("int"); break;
      case 'J': comp = jc_class_for_name("long"); break;
      case 'F': comp = jc_class_for_name("float"); break;
      case 'D': comp = jc_class_for_name("double"); break;
      default: dyn_format_error("Bad array descriptor");
    }
  }
  pthread_mutex_lock(&g_dyn_array_mu);
  if (loader == 0 || dyn_loader_is_global(loader)) {
    existing = jc_class_for_name(desc);
  } else {
    existing = jc_class_lookup_runtime(loader, desc);
    if (existing == NULL) existing = jc_classloader_find_loaded_by_name(loader, desc);
  }
  jc_class *k = existing != NULL ? existing : dyn_make_array_class(loader, desc, comp);
  pthread_mutex_unlock(&g_dyn_array_mu);
  return k;
}

/* -------------------------------------------------------- class construction */

static int64_t dyn_cp_const(JcDynClass *dc, uint16_t cp_idx, int32_t *ok) {
  *ok = 1;
  if (cp_idx == 0 || cp_idx >= dc->cp_count) { *ok = 0; return 0; }
  DynCp *e = &dc->cp[cp_idx];
  switch (e->tag) {
    case 3: return (int64_t)e->i32;
    case 4: return (int64_t)(uint32_t)e->i32;
    case 5: case 6: return e->i64;
    case 8: {
      const char *s = cp_utf8(dc, e->a);
      return dyn_str(s);
    }
    default: *ok = 0; return 0;
  }
}

static int64_t norm_desc(char d, int64_t v) {
  switch (d) {
    case 'Z': return v != 0 ? 1 : 0;
    case 'B': return (int64_t)(int8_t)v;
    case 'C': return (int64_t)(uint16_t)v;
    case 'S': return (int64_t)(int16_t)v;
    case 'I': return (int64_t)(int32_t)v;
    case 'F': return (int64_t)(uint32_t)v;
    default: return v;
  }
}

static int32_t method_matches(JcDynMethod *m, const char *name, const char *desc,
                              int32_t want_static) {
  if (strcmp(m->name, name) != 0 || strcmp(m->desc, desc) != 0) return 0;
  int32_t st = (m->access & 0x0008) != 0;
  if (want_static >= 0 && st != want_static) return 0;
  return 1;
}

static JcDynClass *g_building_info; /* set while constructing a class */

static JcDynClass *dyn_find_info_global(jc_class *k) { return dyn_info_for(k); }

static int64_t fnv_hash(const uint8_t *data, int32_t len) {
  uint64_t h = 14695981039346656037ULL;
  for (int32_t i = 0; i < len; i++) {
    h ^= data[i];
    h *= 1099511628211ULL;
  }
  return (int64_t)h;
}

static jc_class *dyn_define_common(int64_t loader, int64_t name, int64_t bytes,
                                   int32_t off, int32_t len, int32_t hidden,
                                   int32_t nestmate, int32_t strong,
                                   int64_t class_data, jc_class *lookup_cls,
                                   jc_class *reuse, int32_t do_transform) {
  if (bytes == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)bytes;
  if (off < 0 || len < 0 || (int64_t)off + (int64_t)len > (int64_t)arr->length)
    jc_throw_aioobe();
  if (len <= 0) dyn_format_error("Empty class file");
  uint8_t *input = (uint8_t *)GC_MALLOC((size_t)len);
  memcpy(input, arr->data + off, (size_t)len);
  int32_t input_len = len;
  uint8_t *raw = input;
  int32_t raw_len = input_len;
  if (do_transform) {
    JcDynClass *preview = parse_class_bytes(input, input_len);
    const char *pre_actual = cp_class_name(preview, (uint16_t)preview->cp[0].i32);
    raw = jc_instrument_transform_raw(loader, pre_actual, NULL, 0, input, input_len, &raw_len);
    if (raw == NULL) { raw = input; raw_len = input_len; }
  }
  len = raw_len;
  JcDynClass *old_info = reuse != NULL ? dyn_info_for(reuse) : NULL;
  JcDynClass *dc = parse_class_bytes(raw, len);
  dc->orig_bytes = input;
  dc->orig_len = input_len;
  dc->loader = loader;
  uint16_t this_class = (uint16_t)dc->cp[0].i32;
  uint16_t super_class = (uint16_t)(dc->cp[0].i64 >> 16);
  uint16_t iface_count = (uint16_t)(dc->cp[0].i64 & 0xFFFF);
  uint16_t *iface_idxs = (uint16_t *)(intptr_t)dc->cp[0].cache;
  uint16_t access = dc->cp[0].b;
  const char *actual = cp_class_name(dc, this_class);
  if (name != 0) {
    char *req = NULL;
    jc_string *s = (jc_string *)(intptr_t)name;
    req = (char *)GC_MALLOC((size_t)s->length * 3 + 1);
    size_t n = 0;
    for (int32_t i = 0; i < s->length; i++) {
      uint32_t c = s->chars[i];
      if (c < 0x80) req[n++] = (char)c;
      else if (c < 0x800) { req[n++] = (char)(0xC0 | (c >> 6)); req[n++] = (char)(0x80 | (c & 0x3F)); }
      else { req[n++] = (char)(0xE0 | (c >> 12)); req[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); req[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    req[n] = '\0';
    for (size_t i = 0; i < n; i++) if (req[i] == '.') req[i] = '/';
    if (strcmp(req, actual) != 0) {
      char msg[1200];
      char dotted[512];
      size_t rn = strlen(req);
      for (size_t i = 0; i <= rn && i < sizeof dotted; i++) dotted[i] = req[i] == '/' ? '.' : req[i];
      snprintf(msg, sizeof msg, "%s (wrong name: %s)", dotted, actual);
      dyn_throw("java/lang/NoClassDefFoundError", msg);
    }
  }
  if (reuse != NULL) {
    if (reuse->name == NULL || strcmp(reuse->name, actual) != 0) {
      char msg[1200];
      snprintf(msg, sizeof msg, "wrong name: %s", actual);
      dyn_throw("java/lang/NoClassDefFoundError", msg);
    }
  } else if (!hidden) {
    /* Duplicate definition detection (hidden classes are never registered by
       their binary name and may be defined repeatedly). */
    if (loader != 0) {
      jc_class *existing = jc_classloader_find_loaded_by_name(loader, actual);
      if (existing != NULL) {
        char msg[768];
        snprintf(msg, sizeof msg, "attempted duplicate class definition for %s", actual);
        dyn_throw("java/lang/LinkageError", msg);
      }
    }
    pthread_mutex_lock(&g_dyn_mu);
    for (JcDynClass *d = g_dyn; d != NULL; d = d->next) {
      if (!d->is_hidden && d->cls != NULL && d->cls->name != NULL &&
          strcmp(d->cls->name, actual) == 0 && d->loader == loader) {
        pthread_mutex_unlock(&g_dyn_mu);
        char msg[768];
        snprintf(msg, sizeof msg, "attempted duplicate class definition for %s", actual);
        dyn_throw("java/lang/LinkageError", msg);
      }
    }
    pthread_mutex_unlock(&g_dyn_mu);
  }

  jc_class *super = NULL;
  if (super_class != 0) {
    const char *superName = cp_class_name(dc, super_class);
    super = dyn_resolve_class_name(dc, superName);
    if (super != NULL && (super->access_flags & 0x0200)) {
      dyn_throw("java/lang/IncompatibleClassChangeError", "superclass is an interface");
    }
  }
  jc_class **ifaces = NULL;
  if (iface_count > 0) {
    ifaces = (jc_class **)GC_MALLOC(sizeof(jc_class *) * iface_count);
    for (uint16_t i = 0; i < iface_count; i++) {
      const char *in = cp_class_name(dc, iface_idxs[i]);
      ifaces[i] = dyn_resolve_class_name(dc, in);
    }
  }
  jc_class *k;
  if (reuse != NULL) {
    k = reuse;
    k->name = dyn_strdup(actual);
    k->super = super;
    k->kind = 0;
    k->access_flags = access;
    k->class_hash = (uint64_t)fnv_hash(raw, len);
    k->vtable = NULL;
    k->vtable_len = 0;
    k->ifaces = NULL;
    k->iface_count = 0;
    k->interfaces = NULL;
    k->interfaces_count = 0;
    k->nest_members = NULL;
    k->nest_members_count = 0;
    k->declared_classes = NULL;
    k->declared_classes_count = 0;
    k->has_inner = 0;
    k->inner_name = NULL;
    k->outer_class = NULL;
    k->init = NULL;
  } else {
    k = (jc_class *)GC_MALLOC(sizeof(jc_class));
    memset(k, 0, sizeof *k);
    jc_class_ptr_register(k);
    k->name = dyn_strdup(actual);
    k->super = super;
    k->kind = 0;
    k->access_flags = access;
    k->class_hash = (uint64_t)fnv_hash(raw, len);
  }
  int32_t size = super != NULL ? super->size : 8;
  if (size < 8) size = 8;
  k->size = size;
  dc->cls = k;
  dc->is_interface = (access & 0x0200) != 0;
  if (hidden) {
    dc->is_hidden = 1;
    dc->hidden_strong = strong;
    dc->class_data = class_data;
    char *dotted = dyn_dotted(actual);
    int64_t seq = __atomic_add_fetch(&g_hidden_class_seq, 1, __ATOMIC_RELAXED);
    char hd[768];
    snprintf(hd, sizeof hd, "%s/0x%016llx", dotted, (unsigned long long)seq);
    dc->hidden_display = dyn_strdup(hd);
  }
  if (dc->inner_count > 0) {
    for (int32_t i = 0; i < dc->inner_count; i++) {
      DynInnerEntry *ie = &dc->inners[i];
      if (ie->inner < dc->cp_count && dc->cp[ie->inner].tag == 7 &&
          strcmp(cp_class_name(dc, ie->inner), actual) == 0) {
        k->has_inner = 1;
        k->inner_name = ie->inner_name != 0 ? cp_utf8(dc, ie->inner_name) : "";
        if (ie->outer != 0 && ie->outer < dc->cp_count && dc->cp[ie->outer].tag == 7)
          k->outer_class = cp_class_name(dc, ie->outer);
        break;
      }
    }
  }
  k->has_enclosing_method = dc->has_enclosing_method;
  k->enclosing_class = dc->enclosing_class;
  k->enclosing_method = dc->enclosing_method;
  k->enclosing_desc = dc->enclosing_desc;
  k->nest_host = dc->nest_host;
  if (hidden && nestmate && lookup_cls != NULL) {
    const char *host = (lookup_cls->nest_host != NULL && lookup_cls->nest_host[0] != '\0')
                           ? lookup_cls->nest_host
                           : lookup_cls->name;
    if (host != NULL && host[0] != '\0') k->nest_host = dyn_strdup(host);
  }
  jc_class_register_runtime(k, loader);
  jc_class_meta *kmeta = k->meta;
  if (kmeta != NULL) kmeta->dyn_info = dc;

  /* Lay out fields and static slots. */
  for (int32_t i = 0; i < dc->field_count; i++) {
    JcDynField *f = &dc->fields[i];
    if (f->is_static) {
      f->static_slot = (int64_t *)jc_method_area_alloc(kmeta, JC_MA_DYNAMIC, sizeof(int64_t));
      *f->static_slot = 0;
      int32_t kept = 0;
      if (old_info != NULL) {
        for (int32_t oi = 0; oi < old_info->field_count; oi++) {
          JcDynField *of = &old_info->fields[oi];
          if (of->is_static && strcmp(of->name, f->name) == 0 &&
              strcmp(of->desc, f->desc) == 0 && of->static_slot != NULL) {
            *f->static_slot = *of->static_slot;
            kept = 1;
            break;
          }
        }
      }
      if (!kept && f->has_const) {
        int32_t ok = 0;
        int64_t v = dyn_cp_const(dc, (uint16_t)f->const_cp, &ok);
        if (ok) {
          char fd = f->desc[0];
          *f->static_slot = (fd == 'L' || fd == '[') ? v : norm_desc(fd, v);
        }
      }
    } else {
      f->offset = size;
      size += 8;
    }
  }
  k->size = size;

  /* Install methods, trampolines and reflection metadata. */
  dc->r_methods = (jc_reflect_method *)jc_method_area_alloc(
      kmeta, JC_MA_DYNAMIC, sizeof(jc_reflect_method) *
      (size_t)(dc->method_count ? dc->method_count : 1));
  int32_t rm_count = 0;
  for (int32_t i = 0; i < dc->method_count; i++) {
    JcDynMethod *m = &dc->methods[i];
    m->cls = k;
    m->owner_info = dc;
    int32_t is_abstract = (m->access & 0x0400) != 0;
    int32_t is_native = (m->access & 0x0100) != 0;
    if (m->code != NULL && !is_abstract && !is_native) {
      if (g_next_slot >= JC_MAX_TRAMPOLINES) {
        dyn_throw("java/lang/UnsupportedOperationException",
                  "runtime-generated class exceeds dynamic method table capacity");
      }
      m->slot = g_next_slot++;
      m->trampoline = jc_dyn_trampoline_at(m->slot);
      dyn_slot_table()[m->slot] = m;
    }
    if (strcmp(m->name, "<clinit>") == 0) {
      if (m->trampoline != NULL) k->init = (void (*)(void))m->trampoline;
      continue;
    }
    jc_reflect_method *rm = &dc->r_methods[rm_count++];
    rm->name = m->name;
    rm->desc = m->desc;
    rm->fn = m->trampoline;
    rm->access = m->access;
    rm->pcount = m->arg_count;
    rm->ctor = strcmp(m->name, "<init>") == 0;
    if (m->exc_type_count > 0) {
      jc_class **exs = (jc_class **)jc_method_area_alloc(
          kmeta, JC_MA_DYNAMIC, sizeof(jc_class *) * (size_t)m->exc_type_count);
      int32_t en = 0;
      for (int32_t j = 0; j < m->exc_type_count; j++) {
        uint16_t ei = m->exc_type_idxs[j];
        if (ei < dc->cp_count && dc->cp[ei].tag == 7) {
          jc_class *ek = dyn_resolve_class_name(dc, cp_class_name(dc, ei));
          if (ek != NULL) exs[en++] = ek;
        }
      }
      rm->exceptions = (jc_class *const *)exs;
      rm->exception_count = en;
    }
  }
  dc->r_method_count = rm_count;

  dc->r_fields = (jc_reflect_field *)jc_method_area_alloc(
      kmeta, JC_MA_DYNAMIC, sizeof(jc_reflect_field) *
      (size_t)(dc->field_count ? dc->field_count : 1));
  for (int32_t i = 0; i < dc->field_count; i++) {
    JcDynField *f = &dc->fields[i];
    dc->r_fields[i].name = f->name;
    dc->r_fields[i].desc = f->desc;
    dc->r_fields[i].access = f->access;
    dc->r_fields[i].offset = f->offset;
    dc->r_fields[i].addr = f->is_static ? (int64_t)(intptr_t)f->static_slot : 0;
  }
  dc->r_field_count = dc->field_count;
  dc->r_class.cls = k;
  dc->r_class.methods = dc->r_methods;
  dc->r_class.mcount = dc->r_method_count;
  dc->r_class.fields = dc->r_fields;
  dc->r_class.fcount = dc->r_field_count;
  dc->r_class.init = k->init;

  /* Build a compatible vtable for compiled superclass call sites. */
  int32_t vt_len = super != NULL ? super->vtable_len : 0;
  if (vt_len < 1) vt_len = 1;
  void **vt = (void **)jc_method_area_alloc(kmeta, JC_MA_VTABLE,
                                            sizeof(void *) * (size_t)vt_len);
  const char **vnames = (const char **)jc_method_area_alloc(
      kmeta, JC_MA_VTABLE, sizeof(const char *) * (size_t)vt_len);
  const char **vdescs = (const char **)jc_method_area_alloc(
      kmeta, JC_MA_VTABLE, sizeof(const char *) * (size_t)vt_len);
  for (int32_t i = 0; i < vt_len; i++) {
    vt[i] = NULL;
    vnames[i] = NULL;
    vdescs[i] = NULL;
    if (super != NULL && i < super->vtable_len && super->vtable != NULL) vt[i] = super->vtable[i];
    const char *sn = NULL, *sd = NULL;
    if (super != NULL) dyn_vtable_slot_info(super, i, &sn, &sd);
    if (sn == NULL && i == 0 && (super == NULL || strcmp(super->name, "java/lang/Object") == 0)) {
      sn = "toString";
      sd = "()Ljava/lang/String;";
    }
    vnames[i] = sn;
    vdescs[i] = sd;
    if (sn == NULL || sd == NULL) continue;
    for (int32_t j = 0; j < dc->method_count; j++) {
      JcDynMethod *m = &dc->methods[j];
      if ((m->access & (0x0008 | 0x0002)) != 0) continue;
      if (strcmp(m->name, "<init>") == 0 || strcmp(m->name, "<clinit>") == 0) continue;
      if (strcmp(m->name, sn) == 0 && strcmp(m->desc, sd) == 0) {
        if (m->trampoline != NULL) vt[i] = m->trampoline;
        break;
      }
    }
  }
  k->vtable_len = vt_len;
  k->vtable = vt;
  dc->v_names = vnames;
  dc->v_descs = vdescs;
  dc->v_count = vt_len;

  /* Direct and transitive interfaces for casts/instanceof and itables. */
  int32_t direct_count = iface_count;
  if (direct_count > 0) {
    jc_class **direct = (jc_class **)jc_method_area_alloc(
        kmeta, JC_MA_DYNAMIC, sizeof(jc_class *) * (size_t)direct_count);
    for (int32_t i = 0; i < direct_count; i++) direct[i] = ifaces[i];
    k->interfaces = (const jc_class *const *)direct;
    k->interfaces_count = direct_count;
  }
  /* Collect transitive interfaces. */
  jc_class **all_ifaces = NULL;
  int32_t all_count = 0, all_cap = 0;
  for (int32_t i = 0; i < direct_count; i++) {
    jc_class *stack[64];
    int32_t sp = 0;
    stack[sp++] = ifaces[i];
    while (sp > 0) {
      jc_class *in = stack[--sp];
      if (in == NULL) continue;
      int32_t seen = 0;
      for (int32_t j = 0; j < all_count; j++) {
        if (all_ifaces[j] == in || strcmp(all_ifaces[j]->name, in->name) == 0) { seen = 1; break; }
      }
      if (seen) continue;
      if (all_count == all_cap) {
        int32_t nc = all_cap == 0 ? 8 : all_cap * 2;
        jc_class **na = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)nc);
        if (all_count > 0) memcpy(na, all_ifaces, sizeof(jc_class *) * (size_t)all_count);
        all_ifaces = na;
        all_cap = nc;
      }
      all_ifaces[all_count++] = in;
      for (int32_t j = 0; j < in->interfaces_count; j++) {
        if (in->interfaces != NULL && in->interfaces[j] != NULL && sp < 64)
          stack[sp++] = (jc_class *)in->interfaces[j];
      }
    }
  }
  if (all_count > 0) {
    jc_iface_method *shared = NULL;
    int32_t shared_count = 0;
    for (int32_t j = 0; j < dc->method_count; j++) {
      JcDynMethod *m = &dc->methods[j];
      if ((m->access & (0x0008 | 0x0002 | 0x0400)) != 0) continue;
      if (strcmp(m->name, "<init>") == 0 || strcmp(m->name, "<clinit>") == 0) continue;
      if (m->trampoline != NULL) shared_count++;
    }
    if (shared_count > 0) {
      shared = (jc_iface_method *)jc_method_area_alloc(
          kmeta, JC_MA_ITABLE, sizeof(jc_iface_method) * (size_t)shared_count);
      int32_t si = 0;
      for (int32_t j = 0; j < dc->method_count; j++) {
        JcDynMethod *m = &dc->methods[j];
        if ((m->access & (0x0008 | 0x0002 | 0x0400)) != 0) continue;
        if (strcmp(m->name, "<init>") == 0 || strcmp(m->name, "<clinit>") == 0) continue;
        if (m->trampoline == NULL) continue;
        shared[si].name = m->name;
        shared[si].desc = m->desc;
        shared[si].fn = m->trampoline;
        si++;
      }
    }
    jc_iface_map *maps = (jc_iface_map *)jc_method_area_alloc(
        kmeta, JC_MA_ITABLE, sizeof(jc_iface_map) * (size_t)all_count);
    for (int32_t i = 0; i < all_count; i++) {
      maps[i].iface = all_ifaces[i];
      maps[i].count = shared_count;
      maps[i].methods = shared;
    }
    k->ifaces = maps;
    k->iface_count = all_count;
  } else if (reuse != NULL) {
    k->ifaces = NULL;
    k->iface_count = 0;
  }

  if (dc->nest_member_count > 0) {
    jc_class **nm = (jc_class **)jc_method_area_alloc(
        kmeta, JC_MA_DYNAMIC, sizeof(jc_class *) * (size_t)dc->nest_member_count);
    int32_t nn = 0;
    for (int32_t i = 0; i < dc->nest_member_count; i++) {
      uint16_t ni = dc->nest_member_idxs[i];
      if (ni >= dc->cp_count || dc->cp[ni].tag != 7) continue;
      const char *nname = cp_class_name(dc, ni);
      jc_class *nk = loader != 0 ? jc_classloader_find_loaded_by_name(loader, nname) : NULL;
      if (nk == NULL) nk = jc_class_for_name(nname);
      if (nk != NULL) nm[nn++] = nk;
    }
    k->nest_members = (const jc_class *const *)nm;
    k->nest_members_count = nn;
  }
  if (dc->inner_count > 0) {
    int32_t dc_count = 0;
    for (int32_t i = 0; i < dc->inner_count; i++) {
      DynInnerEntry *ie = &dc->inners[i];
      if (ie->outer != 0 && ie->outer < dc->cp_count && dc->cp[ie->outer].tag == 7 &&
          strcmp(cp_class_name(dc, ie->outer), actual) == 0) dc_count++;
    }
    if (dc_count > 0) {
      jc_class **decl = (jc_class **)jc_method_area_alloc(
          kmeta, JC_MA_DYNAMIC, sizeof(jc_class *) * (size_t)dc_count);
      int32_t dn = 0;
      for (int32_t i = 0; i < dc->inner_count; i++) {
        DynInnerEntry *ie = &dc->inners[i];
        if (ie->outer == 0 || ie->outer >= dc->cp_count || dc->cp[ie->outer].tag != 7 ||
            strcmp(cp_class_name(dc, ie->outer), actual) != 0) continue;
        if (ie->inner >= dc->cp_count || dc->cp[ie->inner].tag != 7) continue;
        const char *iname = cp_class_name(dc, ie->inner);
        jc_class *ik = loader != 0 ? jc_classloader_find_loaded_by_name(loader, iname) : NULL;
        if (ik == NULL) ik = jc_class_for_name(iname);
        if (ik != NULL) decl[dn++] = ik;
      }
      k->declared_classes = (const jc_class *const *)decl;
      k->declared_classes_count = dn;
    }
  }

  /* Publish global metadata for name lookup; per-loader dynamic classes stay
     reachable only through their loader-owned class metadata so the loader can
     be collected. */
  dc->published = 1;
  if (reuse == NULL) {
    pthread_mutex_lock(&g_dyn_mu);
    if (loader == 0 || dyn_loader_is_global(loader)) {
      dc->next = g_dyn;
      g_dyn = dc;
    }
    dyn_profile_track_locked(dc);
    pthread_mutex_unlock(&g_dyn_mu);
    if (loader != 0) {
      jc_classloader_bind_dynamic(k, loader);
      if (!hidden) jc_classloader_record_dynamic(loader, k);
    }
  }
  (void)g_building_info;
  (void)dyn_find_info_global;
#ifdef JC_DEBUG
  if (reuse == NULL) jc_jvmti_on_class_prepare(k);
#endif
  return k;
}

static jc_class *dyn_define_from_bytes_opts(int64_t loader, int64_t name, int64_t bytes,
                                            int32_t off, int32_t len, int32_t hidden,
                                            int32_t nestmate, int32_t strong,
                                            int64_t class_data, jc_class *lookup_cls) {
  return dyn_define_common(loader, name, bytes, off, len, hidden, nestmate, strong,
                           class_data, lookup_cls, NULL, 1);
}

jc_class *jc_dynamic_define_from_bytes(int64_t loader, int64_t name, int64_t bytes,
                                       int32_t off, int32_t len) {
  return dyn_define_common(loader, name, bytes, off, len, 0, 0, 0, 0, NULL, NULL, 1);
}

jc_class *jc_dynamic_define_from_transformed_bytes(int64_t loader, int64_t name,
                                                    int64_t bytes, int32_t off, int32_t len) {
  return dyn_define_common(loader, name, bytes, off, len, 0, 0, 0, 0, NULL, NULL, 0);
}

int32_t jc_dynamic_original_bytes(jc_class *k, const uint8_t **out, int32_t *len) {
  JcDynClass *info = dyn_info_for(k);
  if (info != NULL && info->orig_bytes != NULL && info->orig_len > 0) {
    if (out != NULL) *out = info->orig_bytes;
    if (len != NULL) *len = info->orig_len;
    return 1;
  }
  return jc_aot_original_bytes(k, out, len);
}

static int32_t aot_parse_quiet(const uint8_t *raw, int32_t len, JcDynClass **out) {
  if (out != NULL) *out = NULL;
  jc_frame *f = (jc_frame *)jc_frame_push();
  if (f == NULL) return 1;
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    JcDynClass *dc = parse_class_bytes(raw, len);
    jc_frame_pop();
    if (out != NULL) *out = dc;
    return 0;
  }
  free(f);
  jc_take_pending();
  return 1;
}

static int32_t aot_schema_validate(JcDynClass *nw, JcDynClass *ol,
                                   jc_class *k, char *msg, int32_t cap) {
  uint16_t nthis = (uint16_t)nw->cp[0].i32;
  uint16_t othis = (uint16_t)ol->cp[0].i32;
  const char *nname = cp_class_name(nw, nthis);
  const char *oname = cp_class_name(ol, othis);
  if (k == NULL || k->name == NULL || nname == NULL || oname == NULL ||
      strcmp(nname, k->name) != 0 || strcmp(oname, k->name) != 0) {
    if (msg && cap > 0) snprintf(msg, (size_t)cap, "class name changed");
    return 3;
  }
  uint16_t nsup = (uint16_t)(nw->cp[0].i64 >> 16);
  uint16_t osup = (uint16_t)(ol->cp[0].i64 >> 16);
  if ((nsup == 0) != (osup == 0) ||
      (nsup != 0 && strcmp(cp_class_name(nw, nsup), cp_class_name(ol, osup)) != 0)) {
    if (msg && cap > 0) snprintf(msg, (size_t)cap, "superclass changed for %s", k->name);
    return 4;
  }
  uint16_t nif = (uint16_t)(nw->cp[0].i64 & 0xFFFF);
  uint16_t oif = (uint16_t)(ol->cp[0].i64 & 0xFFFF);
  if (nif != oif) {
    if (msg && cap > 0) snprintf(msg, (size_t)cap, "interfaces changed for %s", k->name);
    return 4;
  }
  uint16_t *ni = (uint16_t *)(intptr_t)nw->cp[0].cache;
  uint16_t *oi = (uint16_t *)(intptr_t)ol->cp[0].cache;
  for (uint16_t i = 0; i < nif; i++) {
    if (strcmp(cp_class_name(nw, ni[i]), cp_class_name(ol, oi[i])) != 0) {
      if (msg && cap > 0) snprintf(msg, (size_t)cap, "interfaces changed for %s", k->name);
      return 4;
    }
  }
  if ((uint16_t)nw->cp[0].b != (uint16_t)ol->cp[0].b) {
    if (msg && cap > 0) snprintf(msg, (size_t)cap, "class modifiers changed for %s", k->name);
    return 5;
  }
  if (nw->field_count != ol->field_count) {
    if (msg && cap > 0) snprintf(msg, (size_t)cap, "field schema changed for %s", k->name);
    return 5;
  }
  for (int32_t i = 0; i < nw->field_count; i++) {
    JcDynField *nf = &nw->fields[i];
    JcDynField *match = NULL;
    for (int32_t j = 0; j < ol->field_count; j++) {
      JcDynField *of = &ol->fields[j];
      if (strcmp(nf->name, of->name) == 0 && strcmp(nf->desc, of->desc) == 0) {
        match = of;
        break;
      }
    }
    if (match == NULL || nf->access != match->access) {
      if (msg && cap > 0) snprintf(msg, (size_t)cap, "field schema changed for %s", k->name);
      return 5;
    }
  }
  if (nw->method_count != ol->method_count) {
    if (msg && cap > 0) snprintf(msg, (size_t)cap, "method schema changed for %s", k->name);
    return 5;
  }
  for (int32_t i = 0; i < nw->method_count; i++) {
    JcDynMethod *nm = &nw->methods[i];
    JcDynMethod *match = NULL;
    for (int32_t j = 0; j < ol->method_count; j++) {
      JcDynMethod *om = &ol->methods[j];
      if (strcmp(nm->name, om->name) == 0 && strcmp(nm->desc, om->desc) == 0) {
        match = om;
        break;
      }
    }
    if (match == NULL || nm->access != match->access) {
      if (msg && cap > 0) snprintf(msg, (size_t)cap, "method schema changed for %s", k->name);
      return 5;
    }
  }
  return 0;
}

static int32_t aot_validate_inner(jc_class *k, const uint8_t *raw, int32_t len,
                                  char *msg, int32_t msgcap) {
  const uint8_t *orig = NULL;
  int32_t orig_len = 0;
  if (!jc_aot_original_bytes(k, &orig, &orig_len) || orig == NULL) {
    if (msg && msgcap > 0) snprintf(msg, (size_t)msgcap, "no original bytes for %s",
                                    k && k->name ? k->name : "?");
    return 1;
  }
  if (raw == NULL || len <= 0) {
    if (msg && msgcap > 0) snprintf(msg, (size_t)msgcap, "Empty class file");
    return 2;
  }
  JcDynClass *nw = NULL, *ol = NULL;
  if (aot_parse_quiet(raw, len, &nw) != 0 || nw == NULL) {
    if (msg && msgcap > 0) snprintf(msg, (size_t)msgcap, "malformed class file");
    return 2;
  }
  if (aot_parse_quiet(orig, orig_len, &ol) != 0 || ol == NULL) {
    if (msg && msgcap > 0) snprintf(msg, (size_t)msgcap, "malformed original class file");
    return 1;
  }
  return aot_schema_validate(nw, ol, k, msg, msgcap);
}

int32_t jc_aot_validate_redefine(jc_class *k, const uint8_t *raw, int32_t len,
                                 char *msg, int32_t msgcap) {
  if (msg && msgcap > 0) msg[0] = 0;
  if (k == NULL || !jc_aot_class_has_bytes(k)) {
    if (msg && msgcap > 0) snprintf(msg, (size_t)msgcap, "class is not AOT modifiable");
    return 1;
  }
  jc_frame *f = (jc_frame *)jc_frame_push();
  if (f == NULL) return 2;
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int32_t r = aot_validate_inner(k, raw, len, msg, msgcap);
    jc_frame_pop();
    return r;
  }
  free(f);
  jc_take_pending();
  if (msg && msgcap > 0) snprintf(msg, (size_t)msgcap, "malformed class file");
  return 2;
}

static void aot_install_overlay(jc_class *k, const uint8_t *raw, int32_t len) {
  const uint8_t *orig = NULL;
  int32_t orig_len = 0;
  jc_aot_original_bytes(k, &orig, &orig_len);
  JcDynClass *dc = parse_class_bytes(raw, len);
  dc->cls = k;
  dc->loader = jc_class_get_classloader((int64_t)(intptr_t)k);
  dc->orig_bytes = orig;
  dc->orig_len = orig_len;
  dc->published = 1;
  dc->aot_overlay = 1;
  for (int32_t i = 0; i < dc->method_count; i++) {
    dc->methods[i].cls = k;
    dc->methods[i].owner_info = dc;
  }
  jc_class_meta *meta = jc_class_meta_for(k, 1);
  if (meta != NULL) meta->dyn_info = dc;
  __atomic_store_n(&jc_aot_redef_active, 1, __ATOMIC_RELEASE);
}

void jc_dynamic_redefine_class_bytes(jc_class *k, const uint8_t *raw, int32_t len) {
  if (k == NULL) {
    dyn_throw("java/lang/NullPointerException", "class is null");
    return;
  }
  if (raw == NULL || len <= 0) {
    dyn_throw("java/lang/ClassFormatError", "Empty class file");
    return;
  }
  JcDynClass *info = dyn_info_for(k);
  if (jc_aot_class_has_bytes(k) && (info == NULL || info->aot_overlay)) {
    char msg[512];
    int32_t v = jc_aot_validate_redefine(k, raw, len, msg, (int32_t)sizeof msg);
    if (v == 2 || v == 3) {
      dyn_throw("java/lang/ClassFormatError", msg[0] ? msg : "malformed class file");
      return;
    }
    if (v == 4 || v == 5) {
      dyn_throw("java/lang/UnsupportedOperationException",
                msg[0] ? msg : "unsupported class redefinition");
      return;
    }
    if (v != 0) {
      dyn_throw("java/lang/instrument/UnmodifiableClassException",
                msg[0] ? msg : "unsupported class redefinition");
      return;
    }
    aot_install_overlay(k, raw, len);
    return;
  }
  if (info == NULL) {
    dyn_throw("java/lang/instrument/UnmodifiableClassException", "not a dynamic class");
    return;
  }
  if (info->is_hidden) {
    dyn_throw("java/lang/instrument/UnmodifiableClassException", "hidden class cannot be redefined");
    return;
  }
  int64_t loader = info->loader;
  jc_class *arrk = jc_class_for_name("[B");
  if (arrk == NULL) {
    dyn_throw("java/lang/InternalError", "byte array class not loaded");
    return;
  }
  jc_array *a = (jc_array *)jc_newarray(arrk, len, 1);
  memcpy(a->data, raw, (size_t)len);
  dyn_define_common(loader, 0, (int64_t)(intptr_t)a, 0, len, 0, 0, 0, 0, NULL, k, 0);
}

#ifdef JC_DEBUG
const char *jc_dynamic_source_file(jc_class *k) {
  JcDynClass *info = dyn_info_for(k);
  return info != NULL ? info->source_file : NULL;
}

int32_t jc_dynamic_method_debug(jc_class *k, const char *name, const char *desc,
                                const uint8_t **code, int32_t *code_len,
                                int32_t *max_locals, int32_t *max_stack,
                                int32_t *access, const uint8_t **orig_bytes,
                                int32_t *orig_len, const int32_t **line_bci,
                                const int32_t **line_num, int32_t *line_count,
                                const int32_t **local_start, const int32_t **local_len,
                                const int32_t **local_slot, const char ***local_name,
                                const char ***local_desc, int32_t *local_count) {
  JcDynClass *info = dyn_info_for(k);
  if (info == NULL || name == NULL || desc == NULL) return 0;
  for (int32_t i = 0; i < info->method_count; i++) {
    JcDynMethod *m = &info->methods[i];
    if (strcmp(m->name, name) != 0 || strcmp(m->desc, desc) != 0) continue;
    if (code) *code = m->code;
    if (code_len) *code_len = m->code_len;
    if (max_locals) *max_locals = m->max_locals;
    if (max_stack) *max_stack = m->max_stack;
    if (access) *access = m->access;
    if (orig_bytes) *orig_bytes = info->orig_bytes;
    if (orig_len) *orig_len = info->orig_len;
    if (line_bci) *line_bci = m->line_bci;
    if (line_num) *line_num = m->line_num;
    if (line_count) *line_count = m->line_count;
    if (local_start) *local_start = m->local_start;
    if (local_len) *local_len = m->local_len;
    if (local_slot) *local_slot = m->local_slot;
    if (local_name) *local_name = m->local_name;
    if (local_desc) *local_desc = m->local_desc;
    if (local_count) *local_count = m->local_count;
    return 1;
  }
  return 0;
}
#endif

void jc_dynamic_before_init(jc_class *k) {
  if (k == NULL) return;
  if (k->super != NULL) jc_ensure_class(k->super);
  /* Initialize superinterfaces declaring default methods is omitted; dynamic
     interfaces generated by bytecode tools rarely carry defaults. */
}

/* ------------------------------------------------------- interpreter */

static int32_t dyn_find_dynamic_method(jc_class *cls, const char *name, const char *desc,
                                       int32_t want_static, JcDynMethod **out) {
  for (jc_class *c = cls; c != NULL; c = c->super) {
    JcDynClass *info = dyn_info_for(c);
    if (info == NULL) continue;
    for (int32_t i = 0; i < info->method_count; i++) {
      JcDynMethod *m = &info->methods[i];
      if (method_matches(m, name, desc, want_static)) {
        *out = m;
        return 1;
      }
    }
  }
  return 0;
}

static int32_t dyn_find_declared_dynamic_method(jc_class *cls, const char *name,
                                                const char *desc, JcDynMethod **out) {
  JcDynClass *info = dyn_info_for(cls);
  if (info == NULL) return 0;
  for (int32_t i = 0; i < info->method_count; i++) {
    if (method_matches(&info->methods[i], name, desc, -1)) {
      *out = &info->methods[i];
      return 1;
    }
  }
  return 0;
}

static int64_t dyn_abi_call(void *fn, const int64_t *args, int32_t argc, int32_t has_ret) {
  if (fn == NULL) dyn_throw("java/lang/AbstractMethodError", "method has no implementation");
  if (argc > DYN_MAX_ARGS) dyn_throw("java/lang/UnsupportedOperationException", "too many arguments for dynamic call");
  jc_abi_type ret = jc_abi_scalar(has_ret ? JC_ABI_I64 : JC_ABI_VOID);
  jc_abi_type types[DYN_MAX_ARGS];
  jc_abi_value vals[DYN_MAX_ARGS];
  for (int32_t i = 0; i < argc; i++) {
    types[i] = jc_abi_scalar(JC_ABI_I64);
    vals[i].data = &args[i];
    vals[i].size = sizeof(int64_t);
  }
  int64_t out = 0;
  int rc = jc_abi_call(fn, &ret, types, argc, -1, vals, has_ret ? &out : NULL);
  if (rc != 0) dyn_throw("java/lang/InternalError", "dynamic call ABI bridge failed");
  return out;
}

static int64_t dyn_exec_method(JcDynMethod *m, const int64_t *args, int32_t argc);
static DynLambdaSite *dyn_make_lambda_site(JcDynClass *cur, const char *iname,
                                           const char *idesc, DynBsm *bsm);

static int64_t dyn_builtin_call(const char *owner, const char *name, const char *desc,
                                int32_t mode, const int64_t *args, int32_t argc,
                                jc_class *caller, int32_t *found) {
  *found = 0;
  if (owner == NULL || name == NULL || desc == NULL) return 0;
  JcDynBuiltinCall bc;
  memset(&bc, 0, sizeof bc);
  if (argc > (int32_t)(sizeof(bc.args) / sizeof(bc.args[0])))
    dyn_throw("java/lang/UnsupportedOperationException", "too many arguments for builtin call");
  for (int32_t i = 0; i < argc; i++) bc.args[i] = args[i];
  bc.argc = argc;
  bc.caller_cls = caller;
  bc.owner_cls = jc_class_for_name(owner);
  int64_t out = 0;
  if (jc_attach_dyn_invoke(owner, name, desc, mode, args, argc, &out)) {
    *found = 1;
    return out;
  }
  if (!jc_dyn_builtin_invoke(owner, name, desc, mode, &bc, &out)) return 0;
  *found = 1;
  return out;
}

static int64_t dyn_call_compiled(void *fn, const int64_t *args, int32_t argc,
                                 int32_t has_ret) {
  return dyn_abi_call(fn, args, argc, has_ret);
}

static void dyn_push0(int64_t *st, int32_t *sp, int32_t cap, int64_t v);
static int64_t dyn_pop0(int64_t *st, int32_t *sp);

static int64_t dyn_invoke(JcDynClass *cur, int32_t opcode, uint16_t cp_idx,
                          int64_t *args, int32_t argc, int32_t *found_out) {
  *found_out = 0;
  jc_class *cur_cls = cur != NULL ? cur->cls : NULL;
  const char *owner = NULL, *name = NULL, *desc = NULL;
  cp_member(cur, cp_idx, &owner, &name, &desc);
  char kinds[64];
  int32_t np = 0;
  char retk = dyn_desc_params(desc, kinds, 64, &np);
  int32_t is_static = (opcode == 0xb8);
  int32_t is_special = (opcode == 0xb7);
  int32_t is_interface = (opcode == 0xb9);
  int32_t is_virtual = (opcode == 0xb6 || is_interface);
  int64_t receiver = 0;
  if (!is_static) receiver = args[0];
  if (!is_static && !is_special && receiver == 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "Cannot invoke \"%s.%s%s\" because object is null", owner, name, desc);
    dyn_throw("java/lang/NullPointerException", msg);
  }
  jc_class *owner_cls = dyn_resolve_class_name(cur, owner);
  if (is_static) {
    jc_ensure_class(owner_cls);
    JcDynMethod *dm = NULL;
    if (dyn_find_dynamic_method(owner_cls, name, desc, 1, &dm) ||
        dyn_find_dynamic_method(owner_cls, name, desc, -1, &dm)) {
      if (strcmp(dm->name, "<init>") == 0 || strcmp(dm->name, "<clinit>") == 0) {
        dyn_throw("java/lang/IncompatibleClassChangeError", "bad static method");
      }
      if (dm->code == NULL) dyn_throw("java/lang/AbstractMethodError", name);
      *found_out = 1;
      return dyn_exec_method(dm, args, argc);
    }
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(owner_cls, name, desc, 1, 0, &info) && info.fn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
    int32_t found = 0;
    int64_t r = dyn_builtin_call(owner, name, desc, 0, args, argc, cur_cls, &found);
    if (found) { *found_out = 1; return r; }
    char msg[512];
    snprintf(msg, sizeof msg, "%s.%s%s", owner, name, desc);
    dyn_throw("java/lang/NoSuchMethodError", msg);
  }
  if (is_special) {
    jc_class *target = owner_cls;
    JcDynMethod *dm = NULL;
    if (strcmp(name, "<init>") == 0 || strcmp(name, "<clinit>") == 0) {
      if (dyn_find_declared_dynamic_method(target, name, desc, &dm)) {
        *found_out = 1;
        return dyn_exec_method(dm, args, argc);
      }
    } else if (dyn_find_declared_dynamic_method(target, name, desc, &dm)) {
      *found_out = 1;
      return dyn_exec_method(dm, args, argc);
    }
    if (dm == NULL && dyn_find_dynamic_method(target, name, desc, 0, &dm)) {
      *found_out = 1;
      return dyn_exec_method(dm, args, argc);
    }
    jc_reflect_method_info info;
    int32_t supers = 1;
    if (jc_reflect_lookup_method(target, name, desc, supers, 1, &info) && info.fn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
    int32_t found = 0;
    int64_t r = dyn_builtin_call(owner, name, desc, 0, args, argc, cur_cls, &found);
    if (found) { *found_out = 1; return r; }
    char msg[512];
    snprintf(msg, sizeof msg, "%s.%s%s", owner, name, desc);
    dyn_throw("java/lang/NoSuchMethodError", msg);
  }
  /* Virtual / interface dispatch. */
  jc_class *recv_cls = jc_class_of(receiver);
  JcDynMethod *dm = NULL;
  if (recv_cls != NULL && dyn_find_dynamic_method(recv_cls, name, desc, 0, &dm)) {
    if (dm->code == NULL) {
      // Try an inherited compiled implementation below; only throw if absent.
      jc_reflect_method_info info;
      if (jc_reflect_lookup_method(recv_cls, name, desc, 1, 0, &info) && info.fn != NULL) {
        *found_out = 1;
        return dyn_call_compiled(info.fn, args, argc, retk != 'V');
      }
      char msg[512];
      snprintf(msg, sizeof msg, "%s.%s%s", recv_cls->name, name, desc);
      dyn_throw("java/lang/AbstractMethodError", msg);
    }
    *found_out = 1;
    return dyn_exec_method(dm, args, argc);
  }
  if (recv_cls != NULL) {
    /* Compiled classes (and dynamic classes inheriting a concrete method from a
       compiled superclass) resolve through the reflection method table. */
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(recv_cls, name, desc, 1, 0, &info) &&
        info.fn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
  }
  int32_t found = 0;
  int64_t r = dyn_builtin_call(owner, name, desc, is_virtual ? 1 : 0, args, argc, cur_cls, &found);
  if (found) { *found_out = 1; return r; }
  if (recv_cls != NULL && owner_cls != NULL) {
    void *ifn = jc_itab_lookup_opt(recv_cls, owner_cls, name, desc);
    if (ifn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(ifn, args, argc, retk != 'V');
    }
  }
  /* Try compiled/reflected owner method as a final fallback. */
  jc_reflect_method_info info;
  if (jc_reflect_lookup_method(owner_cls, name, desc, 1, strcmp(name, "<init>") == 0, &info) &&
      info.fn != NULL) {
    if (is_static && (info.access & 0x0008) == 0) { /* continue */ }
    else {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
  }
  char msg[512];
  snprintf(msg, sizeof msg, "%s.%s%s", owner, name, desc);
  dyn_throw("java/lang/NoSuchMethodError", msg);
  return 0;
}

static void dyn_bounds(int64_t *st, int32_t sp, int32_t cap) {
  if (sp < 0 || sp > cap) dyn_throw("java/lang/InternalError", "operand stack overflow");
}
static void dyn_push0(int64_t *st, int32_t *sp, int32_t cap, int64_t v) {
  if (*sp >= cap) dyn_throw("java/lang/InternalError", "operand stack overflow");
  st[(*sp)++] = v;
}
static int64_t dyn_pop0(int64_t *st, int32_t *sp) {
  if (*sp <= 0) dyn_throw("java/lang/InternalError", "operand stack underflow");
  return st[--(*sp)];
}
static int32_t dyn_pop_i32(int64_t *st, int32_t *sp) { return (int32_t)dyn_pop0(st, sp); }
static int64_t dyn_pop_cat2(int64_t *st, int32_t *sp) {
  if (*sp < 2) dyn_throw("java/lang/InternalError", "operand stack underflow");
  int64_t v = st[*sp - 2];
  *sp -= 2;
  return v;
}
static void dyn_push_ret(int64_t *st, int32_t *sp, int32_t cap, char k, int64_t v) {
  if (k == 'V') return;
  if (k == 'J' || k == 'D') {
    dyn_push0(st, sp, cap, v);
    dyn_push0(st, sp, cap, 0);
  } else {
    dyn_push0(st, sp, cap, v);
  }
}

static int64_t dyn_invoke_no_cp(jc_class *cur_cls, int32_t opcode,
                                const char *owner, const char *name, const char *desc,
                                int64_t *args, int32_t argc, int32_t *found_out);

static jc_class *dyn_class_from_field_desc(JcDynClass *dc, const char *desc) {
  if (desc == NULL || desc[0] == '\0') dyn_format_error("Empty type descriptor");
  if (desc[0] == '[') return dyn_get_array_class(dc != NULL ? dc->loader : 0, desc);
  if (desc[0] == 'L') {
    const char *end = strchr(desc, ';');
    if (end == NULL) dyn_format_error("Bad object descriptor");
    char name[512];
    size_t n = (size_t)(end - desc - 1);
    if (n >= sizeof name) n = sizeof name - 1;
    memcpy(name, desc + 1, n);
    name[n] = '\0';
    return dyn_resolve_class_name(dc, name);
  }
  switch (desc[0]) {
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
  dyn_format_error("Bad field descriptor");
  return NULL;
}

typedef struct DynDescType {
  const char *p;
  int32_t n;
  char kind;
} DynDescType;

static DynDescType dyn_desc_lit(const char *s) {
  DynDescType t;
  t.p = s;
  t.n = (int32_t)strlen(s);
  t.kind = (s[0] == 'L' || s[0] == '[') ? s[0] : s[0];
  return t;
}

static int32_t dyn_desc_is_ref(DynDescType t) {
  return t.kind == 'L' || t.kind == '[';
}

static int32_t dyn_parse_desc_type(const char *p, DynDescType *out, const char **next) {
  if (p == NULL || *p == '\0') return 0;
  const char *start = p;
  char kind = 0;
  if (*p == '[') {
    kind = '[';
    while (*p == '[') p++;
    if (*p == 'L') {
      p++;
      while (*p != '\0' && *p != ';') p++;
      if (*p != ';') return 0;
      p++;
    } else if (*p == 'Z' || *p == 'B' || *p == 'C' || *p == 'S' ||
               *p == 'I' || *p == 'J' || *p == 'F' || *p == 'D') {
      p++;
    } else {
      return 0;
    }
  } else if (*p == 'L') {
    kind = 'L';
    p++;
    while (*p != '\0' && *p != ';') p++;
    if (*p != ';') return 0;
    p++;
  } else if (strchr("ZBCSIJFDV", *p) != NULL) {
    kind = *p;
    p++;
  } else {
    return 0;
  }
  if (out != NULL) {
    out->p = start;
    out->n = (int32_t)(p - start);
    out->kind = kind;
  }
  if (next != NULL) *next = p;
  return 1;
}

static int32_t dyn_parse_method_desc(const char *desc, DynDescType *params,
                                     int32_t max, int32_t *count, DynDescType *ret) {
  if (desc == NULL || desc[0] != '(') return 0;
  const char *p = desc + 1;
  int32_t n = 0;
  while (*p != '\0' && *p != ')') {
    DynDescType t;
    const char *next = NULL;
    if (!dyn_parse_desc_type(p, &t, &next)) return 0;
    if (n >= max) return 0;
    if (params != NULL) params[n] = t;
    n++;
    p = next;
  }
  if (*p != ')') return 0;
  p++;
  if (ret != NULL) {
    const char *next = NULL;
    if (!dyn_parse_desc_type(p, ret, &next) || *next != '\0') return 0;
  }
  if (count != NULL) *count = n;
  return 1;
}

static char *dyn_desc_cstr(DynDescType t) {
  char *out = (char *)GC_MALLOC((size_t)t.n + 1);
  if (t.n > 0) memcpy(out, t.p, (size_t)t.n);
  out[t.n] = '\0';
  return out;
}

static jc_class *dyn_type_class(JcDynClass *dc, DynDescType t) {
  char *s = dyn_desc_cstr(t);
  return dyn_class_from_field_desc(dc, s);
}

static const char *dyn_box_desc_for_kind(char k) {
  switch (k) {
    case 'Z': return "Ljava/lang/Boolean;";
    case 'B': return "Ljava/lang/Byte;";
    case 'C': return "Ljava/lang/Character;";
    case 'S': return "Ljava/lang/Short;";
    case 'I': return "Ljava/lang/Integer;";
    case 'J': return "Ljava/lang/Long;";
    case 'F': return "Ljava/lang/Float;";
    case 'D': return "Ljava/lang/Double;";
  }
  return NULL;
}

static int64_t dyn_convert_bootstrap_value(JcDynClass *dc, DynDescType from,
                                           DynDescType to, int64_t val,
                                           int32_t explicit) {
  int32_t from_ref = dyn_desc_is_ref(from);
  int32_t to_ref = dyn_desc_is_ref(to);
  if (!from_ref && !to_ref) {
    char fb[2] = {from.kind, 0};
    char tb[2] = {to.kind, 0};
    return jc_mh_convert_value(fb, tb, val, explicit);
  }
  if (from_ref && to_ref) {
    if (val == 0) return 0;
    if (to.kind == 'L' && to.n == 18 && memcmp(to.p, "Ljava/lang/Object;", 18) == 0)
      return val;
    if (from.n == to.n && memcmp(from.p, to.p, (size_t)from.n) == 0) return val;
    jc_class *k = dyn_type_class(dc, to);
    return jc_checkcast(val, k);
  }
  if (!from_ref && to_ref) {
    const char *box = dyn_box_desc_for_kind(from.kind);
    if (box == NULL) dyn_throw("java/lang/BootstrapMethodError", "cannot box bootstrap value");
    char fb[2] = {from.kind, 0};
    int64_t boxed = jc_mh_convert_value(fb, box, val, explicit);
    DynDescType bt = dyn_desc_lit(box);
    if (to.kind == 'L' && to.n == 18 && memcmp(to.p, "Ljava/lang/Object;", 18) == 0)
      return boxed;
    if (to.n == bt.n && memcmp(to.p, bt.p, (size_t)to.n) == 0) return boxed;
    jc_class *k = dyn_type_class(dc, to);
    return jc_checkcast(boxed, k);
  }
  /* reference -> primitive */
  char *td = dyn_desc_cstr(to);
  if (explicit) return jc_mh_unbox_to_desc(val, dyn_str(td));
  return jc_mh_convert_value("Ljava/lang/Object;", td, val, 0);
}

static int32_t dyn_array_elem_kind(DynDescType elem) {
  if (dyn_desc_is_ref(elem)) return JC_EL_REF;
  switch (elem.kind) {
    case 'Z': return JC_EL_BOOLEAN;
    case 'B': return JC_EL_BYTE;
    case 'C': return JC_EL_CHAR;
    case 'S': return JC_EL_SHORT;
    case 'I': return JC_EL_INT;
    case 'J': return JC_EL_LONG;
    case 'F': return JC_EL_FLOAT;
    case 'D': return JC_EL_DOUBLE;
  }
  return JC_EL_REF;
}

static int32_t dyn_array_elem_size(DynDescType elem) {
  if (dyn_desc_is_ref(elem)) return 8;
  switch (elem.kind) {
    case 'Z': case 'B': return 1;
    case 'C': case 'S': return 2;
    case 'I': case 'F': return 4;
  }
  return 8;
}

static int64_t dyn_bootstrap_arg_typed(JcDynClass *dc, uint16_t idx, DynDescType *src);

static jc_class *dyn_resolve_const_class(JcDynClass *dc, const char *name) {
  if (name != NULL && name[0] != '\0' && name[1] == '\0') {
    switch (name[0]) {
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
  }
  return dyn_resolve_class_name(dc, name);
}

static int32_t dyn_method_is_varargs(JcDynClass *dc, const char *owner,
                                     const char *name, const char *desc) {
  if (owner == NULL || name == NULL || desc == NULL) return 0;
  jc_class *k = dyn_resolve_class_name(dc, owner);
  if (k == NULL) return 0;
  jc_ensure_class(k);
  JcDynMethod *dm = NULL;
  if (dyn_find_dynamic_method(k, name, desc, 1, &dm) ||
      dyn_find_declared_dynamic_method(k, name, desc, &dm))
    return (dm->access & 0x0080) != 0;
  jc_reflect_method_info info;
  if (jc_reflect_lookup_method(k, name, desc, 1, 0, &info))
    return (info.access & 0x0080) != 0;
  return 0;
}

static int32_t dyn_build_bootstrap_args(JcDynClass *dc, DynBsm *bsm,
                                        const char *site_kind, const char *site_name,
                                        const char *bo, const char *bn, const char *bd,
                                        int64_t lookup, int64_t name,
                                        int64_t third, int64_t *args, int32_t *argc_out) {
  DynDescType params[64], ret;
  int32_t np = 0;
  if (!dyn_parse_method_desc(bd, params, 64, &np, &ret))
    dyn_throw("java/lang/ClassFormatError", "bad bootstrap method descriptor");
  if (np < 3)
    dyn_throw("java/lang/ClassFormatError", "bootstrap method has fewer than three leading parameters");
  if (np > DYN_MAX_ARGS)
    dyn_throw("java/lang/UnsupportedOperationException", "too many bootstrap arguments");
  int32_t fixed = np - 3;
  int32_t varargs = fixed > 0 && params[np - 1].kind == '[' &&
                    dyn_method_is_varargs(dc, bo, bn, bd);
  if (varargs) {
    int32_t prefix = fixed - 1;
    if ((int32_t)bsm->argc < prefix) {
      char msg[256];
      snprintf(msg, sizeof msg, "%s bootstrap %s expects at least %d static arguments, got %u",
               site_kind, site_name, prefix, (unsigned)bsm->argc);
      dyn_throw("java/lang/BootstrapMethodError", msg);
    }
  } else if ((int32_t)bsm->argc != fixed) {
    char msg[256];
    snprintf(msg, sizeof msg, "%s bootstrap %s expects %d static arguments, got %u",
             site_kind, site_name, fixed, (unsigned)bsm->argc);
    dyn_throw("java/lang/BootstrapMethodError", msg);
  }
  int32_t argc = 0;
  args[argc++] = lookup;
  args[argc++] = name;
  args[argc++] = third;
  if (!varargs) {
    for (int32_t i = 0; i < fixed; i++) {
      DynDescType src;
      int64_t v = dyn_bootstrap_arg_typed(dc, bsm->args[i], &src);
      args[argc++] = dyn_convert_bootstrap_value(dc, src, params[3 + i], v, 1);
    }
  } else {
    int32_t prefix = fixed - 1;
    for (int32_t i = 0; i < prefix; i++) {
      DynDescType src;
      int64_t v = dyn_bootstrap_arg_typed(dc, bsm->args[i], &src);
      args[argc++] = dyn_convert_bootstrap_value(dc, src, params[3 + i], v, 1);
    }
    DynDescType arrt = params[np - 1];
    DynDescType elem;
    const char *next = NULL;
    if (!dyn_parse_desc_type(arrt.p + 1, &elem, &next) || next != arrt.p + arrt.n)
      dyn_throw("java/lang/ClassFormatError", "bad bootstrap varargs array descriptor");
    jc_class *arrk = dyn_type_class(dc, arrt);
    int32_t count = (int32_t)bsm->argc - prefix;
    int32_t elem_kind = dyn_array_elem_kind(elem);
    int32_t elem_size = dyn_array_elem_size(elem);
    jc_array *arr = (jc_array *)jc_newarray(arrk, count, elem_size);
    for (int32_t i = 0; i < count; i++) {
      DynDescType src;
      int64_t v = dyn_bootstrap_arg_typed(dc, bsm->args[prefix + i], &src);
      v = dyn_convert_bootstrap_value(dc, src, elem, v, 1);
      jc_arr_store(arr, i, v, elem_kind);
    }
    args[argc++] = (int64_t)(intptr_t)arr;
  }
  *argc_out = argc;
  return 1;
}

static int64_t dyn_call_bootstrap(JcDynClass *dc, const char *bo, const char *bn,
                                  const char *bd, int64_t *args, int32_t argc,
                                  const char *site_kind) {
  int32_t found = 0;
  int64_t res = dyn_invoke_no_cp(dc->cls, 0xb8, bo, bn, bd, args, argc, &found);
  if (!found) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s bootstrap %s.%s%s not found", site_kind, bo, bn, bd);
    dyn_throw("java/lang/BootstrapMethodError", msg);
  }
  return res;
}

static void dyn_bootstrap_target(JcDynClass *dc, uint16_t bsm_idx, const char *site_kind,
                                 const char **bo_out, const char **bn_out, const char **bd_out,
                                 DynBsm **bsm_out) {
  if (bsm_idx >= dc->bsm_count) dyn_format_error("Bad bootstrap index");
  DynBsm *bsm = &dc->bsms[bsm_idx];
  if (bsm->handle == 0 || bsm->handle >= dc->cp_count || dc->cp[bsm->handle].tag != 15)
    dyn_format_error("Bad bootstrap handle");
  DynCp *mh = &dc->cp[bsm->handle];
  if (mh->mhkind != 6) {
    char msg[128];
    snprintf(msg, sizeof msg, "%s bootstrap is not a static method", site_kind);
    dyn_throw("java/lang/ClassFormatError", msg);
  }
  const char *bo = NULL, *bn = NULL, *bd = NULL;
  cp_member(dc, mh->b, &bo, &bn, &bd);
  *bo_out = bo;
  *bn_out = bn;
  *bd_out = bd;
  *bsm_out = bsm;
}

static int64_t dyn_resolve_condy(JcDynClass *dc, uint16_t idx) {
  if (dc == NULL || idx == 0 || idx >= dc->cp_count || dc->cp[idx].tag != 17)
    dyn_format_error("Bad dynamic constant index");
  DynCp *e = &dc->cp[idx];
  if (e->resolved) return e->cache;
  const char *sname = NULL, *sdesc = NULL;
  name_and_type(dc, e->b, &sname, &sdesc);
  DynDescType site_type;
  if (!dyn_parse_desc_type(sdesc, &site_type, NULL) || site_type.p != sdesc ||
      site_type.n != (int32_t)strlen(sdesc))
    dyn_format_error("Bad dynamic constant type descriptor");
  const char *bo = NULL, *bn = NULL, *bd = NULL;
  DynBsm *bsm = NULL;
  dyn_bootstrap_target(dc, e->a, "condy", &bo, &bn, &bd, &bsm);
  jc_class *site_cls = dyn_type_class(dc, site_type);
  int64_t args[DYN_MAX_ARGS];
  int32_t argc = 0;
  dyn_build_bootstrap_args(dc, bsm, "condy", sname, bo, bn, bd,
                           jc_mh_lookup_for_class(dc->cls), dyn_str(sname),
                           (int64_t)(intptr_t)site_cls, args, &argc);
  int64_t res = dyn_call_bootstrap(dc, bo, bn, bd, args, argc, "condy");
  DynDescType bparams[64], ret_type;
  int32_t bnp = 0;
  if (!dyn_parse_method_desc(bd, bparams, 64, &bnp, &ret_type) || ret_type.kind == 'V')
    dyn_throw("java/lang/BootstrapMethodError", "condy bootstrap must return a value");
  res = dyn_convert_bootstrap_value(dc, ret_type, site_type, res, 1);
  e->cache = res;
  e->resolved = 1;
  return res;
}

static int64_t dyn_invoke_custom_indy(JcDynClass *dc, uint16_t idx,
                                      const char *iname, const char *idesc,
                                      const int64_t *jargs, int32_t jargc) {
  if (idx == 0 || idx >= dc->cp_count || dc->cp[idx].tag != 18)
    dyn_format_error("Bad invokedynamic index");
  DynCp *e = &dc->cp[idx];
  const char *bo = NULL, *bn = NULL, *bd = NULL;
  DynBsm *bsm = NULL;
  dyn_bootstrap_target(dc, e->a, "invokedynamic", &bo, &bn, &bd, &bsm);
  if (e->cache == 0) {
    int64_t args[DYN_MAX_ARGS];
    int32_t argc = 0;
    int64_t site_mt = jc_mt_from_desc(dyn_str(idesc), dc->loader);
    dyn_build_bootstrap_args(dc, bsm, "invokedynamic", iname, bo, bn, bd,
                             jc_mh_lookup_for_class(dc->cls), dyn_str(iname),
                             site_mt, args, &argc);
    int64_t res = dyn_call_bootstrap(dc, bo, bn, bd, args, argc, "invokedynamic");
    DynDescType bparams[64], ret_type;
    int32_t bnp = 0;
    if (!dyn_parse_method_desc(bd, bparams, 64, &bnp, &ret_type) ||
        !dyn_desc_is_ref(ret_type))
      dyn_throw("java/lang/BootstrapMethodError", "invokedynamic bootstrap must return a CallSite");
    if (res == 0 ||
        !jc_instanceof(res, jc_class_for_name("java/lang/invoke/CallSite")))
      dyn_throw("java/lang/BootstrapMethodError", "bootstrap did not return a CallSite");
    e->cache = res;
  }
  if (jargc > 16)
    dyn_throw("java/lang/UnsupportedOperationException", "too many invokedynamic arguments");
  int64_t target = jc_callsite_get_target(e->cache);
  int64_t a[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  for (int32_t i = 0; i < jargc; i++) a[i] = jargs[i];
  return jc_mh_invoke(target, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7],
                      a[8], a[9], a[10], a[11], a[12], a[13], a[14], a[15],
                      idesc, 1);
}

static int64_t dyn_bootstrap_arg_typed(JcDynClass *dc, uint16_t idx, DynDescType *src) {
  if (idx == 0 || idx >= dc->cp_count) dyn_format_error("Bad bootstrap argument index");
  DynCp *e = &dc->cp[idx];
  switch (e->tag) {
    case 3: *src = dyn_desc_lit("I"); return (int64_t)e->i32;
    case 4: *src = dyn_desc_lit("F"); return (int64_t)(uint32_t)e->i32;
    case 5: *src = dyn_desc_lit("J"); return e->i64;
    case 6: *src = dyn_desc_lit("D"); return e->i64;
    case 8:
      *src = dyn_desc_lit("Ljava/lang/String;");
      return dyn_str(cp_utf8(dc, e->a));
    case 7: {
      *src = dyn_desc_lit("Ljava/lang/Class;");
      const char *cn = cp_utf8(dc, e->a);
      return (int64_t)(intptr_t)dyn_resolve_const_class(dc, cn);
    }
    case 15: {
      *src = dyn_desc_lit("Ljava/lang/invoke/MethodHandle;");
      const char *ro = NULL, *rn = NULL, *rd = NULL;
      cp_member(dc, e->b, &ro, &rn, &rd);
      jc_class *rk = dyn_resolve_const_class(dc, ro);
      return jc_mh_link_const(e->mhkind, (int64_t)(intptr_t)rk, dyn_str(rn), dyn_str(rd), dc->cls);
    }
    case 16: {
      *src = dyn_desc_lit("Ljava/lang/invoke/MethodType;");
      const char *md = cp_utf8(dc, e->a);
      return jc_mt_from_desc(dyn_str(md), dc->loader);
    }
    case 17: {
      const char *dn = NULL, *dd = NULL;
      name_and_type(dc, e->b, &dn, &dd);
      if (!dyn_parse_desc_type(dd, src, NULL) || src->n != (int32_t)strlen(dd))
        dyn_format_error("Bad nested dynamic constant descriptor");
      return dyn_resolve_condy(dc, idx);
    }
  }
  dyn_format_error("Unsupported dynamic constant bootstrap argument");
  return 0;
}

/* ------------------------------------------------- runtime tiering ---- */

typedef struct DynFieldCache {
  int32_t state;
  int32_t special; /* 1=System.out, 2=System.err, 3=System.in */
  int32_t is_static;
  int32_t offset;
  int64_t addr;
  char fd0;
  const char *owner;
  const char *name;
  const char *desc;
  jc_class *decl;
} DynFieldCache;

typedef struct DynCallCache {
  const char *owner;
  const char *name;
  const char *desc;
  char param_kinds[64];
  int32_t param_count;
  char ret_kind;
  jc_class *spec_cls;
  JcDynMethod *spec_dm;
  void *spec_fn;
  uint32_t spec_hits;
  uint32_t spec_misses;
} DynCallCache;

typedef struct JcDynInstr {
  uint8_t op;
  int32_t pc;
  int32_t target; /* resolved instruction index for branches, -1 if none */
  int32_t a;
  int32_t b;
  int64_t imm;
  uint16_t cp_idx;
  jc_class *cls;
  DynFieldCache field;
  DynCallCache call;
  int32_t sw_count;
  int32_t sw_lo;
  int32_t sw_def;
  int32_t *sw_keys;
  int32_t *sw_targets;
} JcDynInstr;

struct JcDynProgram {
  JcDynMethod *method;
  JcDynClass *info;
  JcDynInstr *instrs;
  int32_t count;
  int32_t code_len;
  int32_t *pc_to_ip;
};

static char *dyn_tier_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)malloc(n + 1);
  if (out != NULL) memcpy(out, s, n + 1);
  return out;
}

static void dyn_site_record(DynSiteProf *sp, jc_class *cls) {
  if (sp == NULL || cls == NULL) return;
  pthread_mutex_lock(&g_prof_mu);
  sp->total++;
  for (int32_t i = 0; i < sp->n; i++) {
    if (sp->top[i].cls == cls) {
      __atomic_add_fetch(&sp->top[i].count, 1, __ATOMIC_RELAXED);
      pthread_mutex_unlock(&g_prof_mu);
      return;
    }
  }
  if (sp->n < 4) {
    DynRecvStat *r = &sp->top[sp->n++];
    r->cls = cls;
    r->name = cls->name;
    r->count = 1;
  }
  pthread_mutex_unlock(&g_prof_mu);
}

static void dyn_tier_load_profile(const char *path) {
  if (path == NULL || path[0] == '\0') return;
  FILE *f = fopen(path, "r");
  if (f == NULL) return;
  char line[2048];
  while (fgets(line, sizeof line, f) != NULL) {
    if (line[0] == '#' || line[0] == '\n' || line[0] == '\0') continue;
    char cls[512], name[512], desc[512], recv[512];
    unsigned long pc = 0, count = 0;
    if (sscanf(line, "call %511s %511s %511s %lu %511s %lu",
               cls, name, desc, &pc, recv, &count) != 6) continue;
    if (count == 0) continue;
    if (g_prof_entry_count == g_prof_entry_cap) {
      int32_t nc = g_prof_entry_cap == 0 ? 16 : g_prof_entry_cap * 2;
      DynProfEntry *ne = (DynProfEntry *)realloc(g_prof_entries, sizeof(DynProfEntry) * (size_t)nc);
      if (ne == NULL) break;
      g_prof_entries = ne;
      g_prof_entry_cap = nc;
    }
    DynProfEntry *e = &g_prof_entries[g_prof_entry_count++];
    memset(e, 0, sizeof *e);
    e->cls = dyn_tier_strdup(cls);
    e->name = dyn_tier_strdup(name);
    e->desc = dyn_tier_strdup(desc);
    e->recv = dyn_tier_strdup(recv);
    e->pc = (int32_t)pc;
    e->count = (uint32_t)count;
  }
  fclose(f);
}

static void dyn_tier_init_once(void) {
  const char *e = getenv("JC_TIERED");
  if (e != NULL && (strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ||
                    strcmp(e, "false") == 0 || strcmp(e, "no") == 0)) {
    g_tier_enabled = 0;
  }
  e = getenv("JC_TIER_THRESHOLD");
  if (e != NULL && *e != '\0') {
    int n = atoi(e);
    if (n > 0) g_tier_threshold = n;
  }
  e = getenv("JC_TIER_STATS");
  if (e != NULL && *e != '\0' && strcmp(e, "0") != 0 && strcmp(e, "off") != 0) {
    g_tier_stats = 1;
  }
  e = getenv("JC_TIER_PROFILE");
  if (e != NULL && *e != '\0') {
    g_tier_prof_in_path = dyn_tier_strdup(e);
    g_tier_prof_out_path = dyn_tier_strdup(e);
  }
  e = getenv("JC_TIER_PROFILE_OUT");
  if (e != NULL && *e != '\0') {
    free(g_tier_prof_out_path);
    g_tier_prof_out_path = dyn_tier_strdup(e);
  }
  if (g_tier_prof_in_path != NULL) dyn_tier_load_profile(g_tier_prof_in_path);
  if (g_tier_prof_out_path != NULL || g_tier_stats) atexit(dyn_tier_atexit);
}

static void dyn_tier_atexit(void) {
  if (g_tier_prof_out_path != NULL) {
    FILE *f = fopen(g_tier_prof_out_path, "w");
    if (f != NULL) {
      fprintf(f, "# jc-tier profile v1\n");
      pthread_mutex_lock(&g_dyn_mu);
      for (int32_t di = 0; di < g_dyn_profile_count; di++) {
        JcDynClass *d = (JcDynClass *)g_dyn_profile_classes[di];
        if (d == NULL || d->cls == NULL || d->cls->name == NULL) continue;
        for (int32_t i = 0; i < d->method_count; i++) {
          JcDynMethod *m = &d->methods[i];
          if (m->code == NULL || m->site_prof == NULL) continue;
          for (int32_t pc = 0; pc < m->code_len; pc++) {
            DynSiteProf *sp = &m->site_prof[pc];
            if (sp->total == 0) continue;
            DynRecvStat top[4];
            int32_t n = 0;
            pthread_mutex_lock(&g_prof_mu);
            n = sp->n > 4 ? 4 : sp->n;
            for (int32_t j = 0; j < n; j++) top[j] = sp->top[j];
            pthread_mutex_unlock(&g_prof_mu);
            for (int32_t j = 0; j < n; j++) {
              if (top[j].count == 0 || top[j].name == NULL) continue;
              fprintf(f, "call %s %s %s %d %s %u\n",
                      d->cls->name, m->name, m->desc, pc, top[j].name, top[j].count);
            }
          }
        }
      }
      pthread_mutex_unlock(&g_dyn_mu);
      fclose(f);
    }
  }
  if (g_tier_stats) {
    fprintf(stderr,
            "jc-tier: enabled=%d threshold=%d recompiled=%llu interpreted=%llu specialized=%llu\n",
            g_tier_enabled, g_tier_threshold, g_tier_recompiled,
            g_tier_interpreted, g_tier_specialized);
  }
}

static jc_class *dyn_tier_pick_receiver(JcDynMethod *m, int32_t pc) {
  jc_class *best_cls = NULL;
  uint32_t best_count = 0;
  if (m->site_prof != NULL && pc >= 0 && pc < m->code_len) {
    DynSiteProf *sp = &m->site_prof[pc];
    pthread_mutex_lock(&g_prof_mu);
    for (int32_t i = 0; i < sp->n; i++) {
      if (sp->top[i].cls != NULL && sp->top[i].count > best_count) {
        best_cls = sp->top[i].cls;
        best_count = sp->top[i].count;
      }
    }
    pthread_mutex_unlock(&g_prof_mu);
  }
  if (m->cls == NULL || m->cls->name == NULL) return best_cls;
  for (int32_t i = 0; i < g_prof_entry_count; i++) {
    DynProfEntry *e = &g_prof_entries[i];
    if (e->pc != pc || e->count <= best_count) continue;
    if (strcmp(e->cls, m->cls->name) != 0 || strcmp(e->name, m->name) != 0 ||
        strcmp(e->desc, m->desc) != 0) continue;
    jc_class *k = NULL;
    if (m->owner_info != NULL && m->owner_info->loader != 0)
      k = jc_classloader_find_loaded_by_name(m->owner_info->loader, e->recv);
    if (k == NULL) k = jc_class_for_name(e->recv);
    if (k != NULL) {
      best_cls = k;
      best_count = e->count;
    }
  }
  return best_cls;
}

static int32_t dyn_be16(const uint8_t *c) {
  return ((int32_t)c[0] << 8) | (int32_t)c[1];
}

static int32_t dyn_be32s(const uint8_t *c) {
  return (int32_t)(((uint32_t)c[0] << 24) | ((uint32_t)c[1] << 16) |
                   ((uint32_t)c[2] << 8) | (uint32_t)c[3]);
}

static JcDynProgram *dyn_tier_decode(JcDynMethod *m) {
  if (m == NULL || m->code == NULL || m->code_len <= 0) return NULL;
  JcDynClass *info = m->owner_info;
  if (info == NULL) info = dyn_info_for(m->cls);
  if (info == NULL) return NULL;
  JcDynProgram *prog = (JcDynProgram *)GC_MALLOC(sizeof(JcDynProgram));
  memset(prog, 0, sizeof *prog);
  prog->method = m;
  prog->info = info;
  prog->code_len = m->code_len;
  prog->instrs = (JcDynInstr *)GC_MALLOC(sizeof(JcDynInstr) * (size_t)m->code_len);
  memset(prog->instrs, 0, sizeof(JcDynInstr) * (size_t)m->code_len);
  const uint8_t *code = m->code;
  int32_t len = m->code_len;
  int32_t pc = 0;
  int32_t count = 0;
  while (pc < len) {
    int32_t start = pc;
    uint8_t op = code[pc++];
    JcDynInstr *in = &prog->instrs[count++];
    in->op = op;
    in->pc = start;
    in->target = -1;
    in->sw_def = -1;
    switch (op) {
      case 0x12:
        if (pc + 1 > len) return NULL;
        in->cp_idx = code[pc++];
        break;
      case 0x13: case 0x14:
        if (pc + 2 > len) return NULL;
        in->cp_idx = (uint16_t)dyn_be16(code + pc);
        pc += 2;
        break;
      case 0x10:
        if (pc + 1 > len) return NULL;
        in->a = (int32_t)(int8_t)code[pc++];
        break;
      case 0x11:
        if (pc + 2 > len) return NULL;
        in->a = (int16_t)dyn_be16(code + pc);
        pc += 2;
        break;
      case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
      case 0x36: case 0x37: case 0x38: case 0x39: case 0x3a:
        if (pc + 1 > len) return NULL;
        in->a = code[pc++];
        break;
      case 0x84:
        if (pc + 2 > len) return NULL;
        in->a = code[pc++];
        in->b = (int8_t)code[pc++];
        break;
      case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e:
      case 0x9f: case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4:
      case 0xa5: case 0xa6: case 0xa7: case 0xa8:
      case 0xc6: case 0xc7:
        if (pc + 2 > len) return NULL;
        in->target = start + (int16_t)dyn_be16(code + pc);
        pc += 2;
        break;
      case 0xc8:
        if (pc + 4 > len) return NULL;
        in->target = start + dyn_be32s(code + pc);
        pc += 4;
        break;
      case 0xaa: {
        int32_t p = pc;
        while ((p & 3) != 0) p++;
        if (p + 12 > len) return NULL;
        int32_t def = dyn_be32s(code + p);
        int32_t lo = dyn_be32s(code + p + 4);
        int32_t hi = dyn_be32s(code + p + 8);
        p += 12;
        if (hi < lo || (int64_t)(hi - lo + 1) * 4 > (int64_t)(len - p)) return NULL;
        int32_t n = hi - lo + 1;
        if (n <= 0 || n > 100000) return NULL;
        in->sw_count = n;
        in->sw_lo = lo;
        in->sw_def = start + def;
        in->sw_targets = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n);
        for (int32_t i = 0; i < n; i++)
          in->sw_targets[i] = start + dyn_be32s(code + p + i * 4);
        pc = p + n * 4;
        break;
      }
      case 0xab: {
        int32_t p = pc;
        while ((p & 3) != 0) p++;
        if (p + 8 > len) return NULL;
        int32_t def = dyn_be32s(code + p);
        int32_t npairs = dyn_be32s(code + p + 4);
        p += 8;
        if (npairs < 0 || (int64_t)npairs * 8 > (int64_t)(len - p)) return NULL;
        in->sw_count = npairs;
        in->sw_def = start + def;
        if (npairs > 0) {
          in->sw_keys = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)npairs);
          in->sw_targets = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)npairs);
          for (int32_t i = 0; i < npairs; i++) {
            in->sw_keys[i] = dyn_be32s(code + p + i * 8);
            in->sw_targets[i] = start + dyn_be32s(code + p + i * 8 + 4);
          }
        }
        pc = p + npairs * 8;
        break;
      }
      case 0xb2: case 0xb3: case 0xb4: case 0xb5: {
        if (pc + 2 > len) return NULL;
        in->cp_idx = (uint16_t)dyn_be16(code + pc);
        pc += 2;
        const char *fo, *fn, *fd;
        cp_member(info, in->cp_idx, &fo, &fn, &fd);
        in->field.owner = fo;
        in->field.name = fn;
        in->field.desc = fd;
        break;
      }
      case 0xb6: case 0xb7: case 0xb8: case 0xb9: {
        if (pc + 2 > len) return NULL;
        in->cp_idx = (uint16_t)dyn_be16(code + pc);
        pc += 2;
        if (op == 0xb9) {
          if (pc + 2 > len) return NULL;
          pc += 2;
        }
        const char *mo, *mn, *md;
        cp_member(info, in->cp_idx, &mo, &mn, &md);
        in->call.owner = mo;
        in->call.name = mn;
        in->call.desc = md;
        in->call.ret_kind = dyn_desc_params(md, in->call.param_kinds, 64,
                                            &in->call.param_count);
        break;
      }
      case 0xba:
        if (pc + 4 > len) return NULL;
        in->cp_idx = (uint16_t)dyn_be16(code + pc);
        pc += 4;
        break;
      case 0xbb: case 0xbd: case 0xc0: case 0xc1:
        if (pc + 2 > len) return NULL;
        in->cp_idx = (uint16_t)dyn_be16(code + pc);
        pc += 2;
        break;
      case 0xbc:
        if (pc + 1 > len) return NULL;
        in->a = code[pc++];
        break;
      case 0xc4: {
        if (pc + 1 > len) return NULL;
        uint8_t wop = code[pc++];
        if (wop == 0x84) {
          if (pc + 4 > len) return NULL;
          in->op = 0x84;
          in->a = dyn_be16(code + pc);
          in->b = (int16_t)dyn_be16(code + pc + 2);
          pc += 4;
        } else if (wop == 0x15 || wop == 0x16 || wop == 0x17 || wop == 0x18 ||
                   wop == 0x19 || wop == 0x36 || wop == 0x37 || wop == 0x38 ||
                   wop == 0x39 || wop == 0x3a) {
          if (pc + 2 > len) return NULL;
          in->op = wop;
          in->a = dyn_be16(code + pc);
          pc += 2;
        } else {
          return NULL;
        }
        break;
      }
      case 0xc5:
        if (pc + 3 > len) return NULL;
        in->cp_idx = (uint16_t)dyn_be16(code + pc);
        in->b = code[pc + 2];
        pc += 3;
        break;
      case 0xa9: case 0xc9:
        return NULL;
      default:
        if (op > 0xc8) return NULL;
        break;
    }
    if (pc > len) return NULL;
  }
  prog->count = count;
  prog->pc_to_ip = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(len + 1));
  for (int32_t i = 0; i <= len; i++) prog->pc_to_ip[i] = -1;
  for (int32_t i = 0; i < count; i++) prog->pc_to_ip[prog->instrs[i].pc] = i;
  for (int32_t i = 0; i < count; i++) {
    JcDynInstr *in = &prog->instrs[i];
    if (in->target >= 0) {
      if (in->target >= len || prog->pc_to_ip[in->target] < 0) return NULL;
      in->target = prog->pc_to_ip[in->target];
    }
    if (in->op == 0xaa || in->op == 0xab) {
      if (in->sw_def < 0 || in->sw_def >= len || prog->pc_to_ip[in->sw_def] < 0) return NULL;
      in->sw_def = prog->pc_to_ip[in->sw_def];
      for (int32_t j = 0; j < in->sw_count; j++) {
        int32_t t = in->sw_targets[j];
        if (t < 0 || t >= len || prog->pc_to_ip[t] < 0) return NULL;
        in->sw_targets[j] = prog->pc_to_ip[t];
      }
    }
  }
  for (int32_t i = 0; i < m->exc_count; i++) {
    if (m->excs[i].handler >= len || prog->pc_to_ip[m->excs[i].handler] < 0) return NULL;
  }
  /* Profile-guided specialization of virtual/interface call sites. */
  for (int32_t i = 0; i < count; i++) {
    JcDynInstr *in = &prog->instrs[i];
    if (in->op != 0xb6 && in->op != 0xb9) continue;
    jc_class *recv = dyn_tier_pick_receiver(m, in->pc);
    if (recv == NULL) continue;
    JcDynMethod *dm = NULL;
    if (dyn_find_dynamic_method(recv, in->call.name, in->call.desc, 0, &dm)) {
      if (dm->code != NULL) {
        in->call.spec_cls = recv;
        in->call.spec_dm = dm;
      }
    } else {
      jc_reflect_method_info rinfo;
      if (jc_reflect_lookup_method(recv, in->call.name, in->call.desc, 1, 0, &rinfo) &&
          rinfo.fn != NULL) {
        in->call.spec_cls = recv;
        in->call.spec_fn = rinfo.fn;
      }
    }
  }
  return prog;
}

static JcDynProgram *dyn_tier_request_compile(JcDynMethod *m) {
  JcDynProgram *p = __atomic_load_n(&m->tier_prog, __ATOMIC_ACQUIRE);
  if (p != NULL) return p;
  if (__atomic_load_n(&m->tier_disabled, __ATOMIC_RELAXED)) return NULL;
  int32_t zero = 0;
  if (!__atomic_compare_exchange_n(&m->tier_compiling, &zero, 1, 0,
                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    while (__atomic_load_n(&m->tier_compiling, __ATOMIC_ACQUIRE)) {
      p = __atomic_load_n(&m->tier_prog, __ATOMIC_ACQUIRE);
      if (p != NULL) return p;
    }
    return __atomic_load_n(&m->tier_prog, __ATOMIC_ACQUIRE);
  }
  p = dyn_tier_decode(m);
  if (p != NULL) {
    __atomic_store_n(&m->tier_prog, p, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_tier_recompiled, 1, __ATOMIC_RELAXED);
  } else {
    __atomic_store_n(&m->tier_disabled, 1, __ATOMIC_RELEASE);
  }
  __atomic_store_n(&m->tier_compiling, 0, __ATOMIC_RELEASE);
  return p;
}

static JcDynProgram *dyn_tier_on_entry(JcDynMethod *m) {
  if (m == NULL || m->code == NULL) return NULL;
  pthread_once(&g_tier_once, dyn_tier_init_once);
  if (!g_tier_enabled) return NULL;
  JcDynProgram *p = __atomic_load_n(&m->tier_prog, __ATOMIC_ACQUIRE);
  if (p != NULL) return p;
  __atomic_add_fetch(&m->tier_calls, 1, __ATOMIC_RELAXED);
  uint32_t ticks = __atomic_add_fetch(&m->tier_ticks, 1, __ATOMIC_RELAXED);
  if ((int32_t)ticks >= g_tier_threshold) return dyn_tier_request_compile(m);
  return NULL;
}

static JcDynProgram *dyn_tier_on_backedge(JcDynMethod *m) {
  if (m == NULL || m->code == NULL || !g_tier_enabled) return NULL;
  JcDynProgram *p = __atomic_load_n(&m->tier_prog, __ATOMIC_ACQUIRE);
  if (p != NULL) return p;
  if (__atomic_load_n(&m->tier_disabled, __ATOMIC_RELAXED)) return NULL;
  uint32_t ticks = __atomic_add_fetch(&m->tier_ticks, 1, __ATOMIC_RELAXED);
  if ((int32_t)ticks >= g_tier_threshold) return dyn_tier_request_compile(m);
  return NULL;
}

static jc_class *dyn_tier_resolve_class(JcDynProgram *p, JcDynInstr *in,
                                        const char *name) {
  jc_class *ck = __atomic_load_n(&in->cls, __ATOMIC_ACQUIRE);
  if (ck != NULL) return ck;
  ck = dyn_resolve_class_name(p->info, name);
  __atomic_store_n(&in->cls, ck, __ATOMIC_RELEASE);
  return ck;
}

static void dyn_tier_resolve_field(JcDynProgram *p, JcDynInstr *in) {
  DynFieldCache *fc = &in->field;
  if (__atomic_load_n(&fc->state, __ATOMIC_ACQUIRE) == 2) return;
  int32_t op = in->op;
  if ((op == 0xb2 || op == 0xb3) && strcmp(fc->owner, "java/lang/System") == 0) {
    if (op == 0xb2) {
      if (strcmp(fc->name, "out") == 0) { __atomic_store_n(&fc->special, 1, __ATOMIC_RELAXED); __atomic_store_n(&fc->state, 2, __ATOMIC_RELEASE); return; }
      if (strcmp(fc->name, "err") == 0) { __atomic_store_n(&fc->special, 2, __ATOMIC_RELAXED); __atomic_store_n(&fc->state, 2, __ATOMIC_RELEASE); return; }
      if (strcmp(fc->name, "in") == 0) { __atomic_store_n(&fc->special, 3, __ATOMIC_RELAXED); __atomic_store_n(&fc->state, 2, __ATOMIC_RELEASE); return; }
    }
  }
  jc_class *fcls = dyn_tier_resolve_class(p, in, fc->owner);
  if (op == 0xb2 || op == 0xb3) jc_ensure_class(fcls);
  jc_class *decl = NULL;
  int32_t is_static = 0, off = 0, access = 0;
  int64_t addr = 0;
  const char *fdesc = NULL;
  if (!jc_reflect_field_lookup_decl(fcls, fc->name, 1, &decl, &is_static, &off, &addr,
                                    &fdesc, &access) ||
      (fdesc != NULL && strcmp(fdesc, fc->desc) != 0)) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s.%s:%s", fc->owner, fc->name, fc->desc);
    dyn_throw("java/lang/NoSuchFieldError", msg);
  }
  __atomic_store_n(&fc->is_static, is_static, __ATOMIC_RELAXED);
  __atomic_store_n(&fc->offset, off, __ATOMIC_RELAXED);
  __atomic_store_n(&fc->addr, addr, __ATOMIC_RELAXED);
  __atomic_store_n(&fc->decl, decl != NULL ? decl : fcls, __ATOMIC_RELAXED);
  fc->fd0 = fdesc != NULL && fdesc[0] ? fdesc[0] : fc->desc[0];
  __atomic_store_n(&fc->state, 2, __ATOMIC_RELEASE);
}

static int64_t dyn_exec_method(JcDynMethod *m, const int64_t *args, int32_t argc) {
  if (m == NULL || m->code == NULL) {
    dyn_throw("java/lang/AbstractMethodError", m ? m->name : "null");
    return 0;
  }
  int32_t max_locals = m->max_locals > 0 ? m->max_locals : 1;
  int32_t max_stack = m->max_stack > 0 ? m->max_stack : 1;
  int32_t stack_cap = max_stack + 32;
  int64_t *locals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(max_locals + 4));
  int64_t *stack = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(stack_cap + 8));
  memset(locals, 0, sizeof(int64_t) * (size_t)(max_locals + 4));
  memset(stack, 0, sizeof(int64_t) * (size_t)(stack_cap + 8));
  int32_t is_static = (m->access & 0x0008) != 0;
  int32_t is_ctor = strcmp(m->name, "<init>") == 0;
  int32_t slot = 0, apos = 0;
  if (!is_static) {
    if (apos < argc) locals[slot++] = args[apos++];
    else slot++;
  }
  char kinds[64];
  int32_t np = 0;
  dyn_desc_params(m->desc, kinds, 64, &np);
  for (int32_t i = 0; i < np; i++) {
    if (apos < argc) locals[slot] = args[apos++];
    slot += (kinds[i] == 'J' || kinds[i] == 'D') ? 2 : 1;
  }
  volatile int32_t pc = 0;
  volatile int32_t sp = 0;
  volatile int32_t last_pc = -1;
  volatile int64_t retval = 0;
  volatile int32_t done = 0;
  volatile int32_t ip = 0;
  JcDynProgram *volatile prog = dyn_tier_on_entry(m);
  int64_t receiver = (!is_static && argc > 0) ? args[0] : 0;
  int64_t prev_loader = jc_method_enter(m->cls, receiver);
  (void)is_ctor;
  jc_stack_check();
#ifdef JC_DEBUG
  if (jc_jvmti_active())
    jc_jvmti_method_entry(m->cls, m->name, m->desc, locals, max_locals, m->access);
#endif
  for (;;) {
    jc_frame *f = (jc_frame *)jc_frame_push();
    jc_frame_arm();
    if (setjmp(f->env) == 0) {
      if (prog != NULL) ip = prog->pc_to_ip[pc];
      if (prog == NULL) {
      __atomic_add_fetch(&g_tier_interpreted, 1, __ATOMIC_RELAXED);
      while (!done) {
        if (pc < 0 || pc >= m->code_len) {
          jc_frame_pop();
          jc_method_leave(prev_loader);
          dyn_throw("java/lang/InternalError", "bytecode pc out of bounds");
        }
        last_pc = pc;
        int32_t op_pc = pc;
#ifdef JC_DEBUG
        if (jc_jvmti_active())
          jc_jvmti_before_pc(m->cls, m->name, m->desc, op_pc, locals, max_locals);
#endif
        uint8_t op = m->code[pc++];
        int32_t spv = sp;
        switch (op) {
          case 0x00: break; /* nop */
          case 0x01: dyn_push0(stack, &spv, stack_cap, 0); break; /* aconst_null */
          case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08:
            dyn_push0(stack, &spv, stack_cap, (int64_t)(op - 0x03)); break;
          case 0x09: case 0x0a:
            dyn_push0(stack, &spv, stack_cap, (int64_t)(op - 0x09)); dyn_push0(stack, &spv, stack_cap, 0); break;
          case 0x0b: case 0x0c: case 0x0d: {
            uint32_t bits = 0;
            if (op == 0x0c) bits = 0x3f800000u;
            else if (op == 0x0d) bits = 0x40000000u;
            dyn_push0(stack, &spv, stack_cap, (int64_t)bits);
            break;
          }
          case 0x0e: case 0x0f: {
            uint64_t bits = (op == 0x0e) ? 0 : 0x3ff0000000000000ULL;
            dyn_push0(stack, &spv, stack_cap, (int64_t)bits); dyn_push0(stack, &spv, stack_cap, 0); break;
          }
          case 0x10: dyn_push0(stack, &spv, stack_cap, (int64_t)(int8_t)m->code[pc++]); break;
          case 0x11: {
            int16_t v = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            dyn_push0(stack, &spv, stack_cap, (int64_t)v);
            break;
          }
          case 0x12: case 0x13: case 0x14: {
            uint16_t idx = (op == 0x12) ? (uint16_t)m->code[pc++] :
                           (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            if (op != 0x12) pc += 2;
            JcDynClass *curinfo = m->owner_info;
            if (idx == 0 || idx >= curinfo->cp_count) dyn_format_error("Bad ldc index");
            DynCp *e = &curinfo->cp[idx];
            if (e->tag == 3) dyn_push0(stack, &spv, stack_cap, (int64_t)e->i32);
            else if (e->tag == 4) dyn_push0(stack, &spv, stack_cap, (int64_t)(uint32_t)e->i32);
            else if (e->tag == 5) { dyn_push0(stack, &spv, stack_cap, e->i64); dyn_push0(stack, &spv, stack_cap, 0); }
            else if (e->tag == 6) { dyn_push0(stack, &spv, stack_cap, e->i64); dyn_push0(stack, &spv, stack_cap, 0); }
            else if (e->tag == 7) {
              if (e->cache == 0) e->cache = (int64_t)(intptr_t)dyn_resolve_class_name(curinfo, cp_class_name(curinfo, idx));
              dyn_push0(stack, &spv, stack_cap, e->cache);
            } else if (e->tag == 8) {
              if (e->cache == 0) {
                const char *s = cp_utf8(curinfo, e->a);
                e->cache = dyn_str(s);
              }
              dyn_push0(stack, &spv, stack_cap, e->cache);
            } else if (e->tag == 16) {
              if (e->cache == 0) {
                const char *d = cp_utf8(curinfo, e->a);
                int64_t mt = jc_mt_from_desc(dyn_str(d), curinfo->loader);
                e->cache = mt;
              }
              dyn_push0(stack, &spv, stack_cap, e->cache);
            } else if (e->tag == 15) {
              if (e->cache == 0) {
                const char *ro, *rn, *rd;
                cp_member(curinfo, e->b, &ro, &rn, &rd);
                jc_class *rk = dyn_resolve_class_name(curinfo, ro);
                int64_t h = jc_mh_link_const(e->mhkind, (int64_t)(intptr_t)rk,
                                             dyn_str(rn), dyn_str(rd), m->cls);
                e->cache = h;
              }
              dyn_push0(stack, &spv, stack_cap, e->cache);
            } else if (e->tag == 17) {
              int64_t v = dyn_resolve_condy(curinfo, idx);
              const char *cn = NULL, *cd = NULL;
              name_and_type(curinfo, e->b, &cn, &cd);
              dyn_push0(stack, &spv, stack_cap, v);
              if (cd != NULL && (cd[0] == 'J' || cd[0] == 'D'))
                dyn_push0(stack, &spv, stack_cap, 0);
            } else {
              dyn_throw("java/lang/UnsupportedOperationException", "unsupported ldc constant");
            }
            break;
          }
          case 0x15: case 0x17: case 0x19: {
            uint8_t idx = m->code[pc++]; dyn_push0(stack, &spv, stack_cap, locals[idx]); break;
          }
          case 0x16: case 0x18: {
            uint8_t idx = m->code[pc++];
            dyn_push0(stack, &spv, stack_cap, locals[idx]);
            dyn_push0(stack, &spv, stack_cap, 0);
            break;
          }
          case 0x1a: case 0x1b: case 0x1c: case 0x1d:
            dyn_push0(stack, &spv, stack_cap, locals[op - 0x1a]); break;
          case 0x1e: case 0x1f: case 0x20: case 0x21:
            dyn_push0(stack, &spv, stack_cap, locals[op - 0x1e]);
            dyn_push0(stack, &spv, stack_cap, 0); break;
          case 0x22: case 0x23: case 0x24: case 0x25:
            dyn_push0(stack, &spv, stack_cap, locals[op - 0x22]); break;
          case 0x26: case 0x27: case 0x28: case 0x29:
            dyn_push0(stack, &spv, stack_cap, locals[op - 0x26]);
            dyn_push0(stack, &spv, stack_cap, 0); break;
          case 0x2a: case 0x2b: case 0x2c: case 0x2d:
            dyn_push0(stack, &spv, stack_cap, locals[op - 0x2a]); break;
          case 0x2e: case 0x2f: case 0x30: case 0x31: case 0x32:
          case 0x33: case 0x34: case 0x35: {
            int32_t idx = dyn_pop_i32(stack, &spv);
            int64_t arr = dyn_pop0(stack, &spv);
            int32_t kind = JC_EL_INT;
            if (op == 0x2e) kind = JC_EL_INT;
            else if (op == 0x2f) kind = JC_EL_LONG;
            else if (op == 0x30) kind = JC_EL_FLOAT;
            else if (op == 0x31) kind = JC_EL_DOUBLE;
            else if (op == 0x32) kind = JC_EL_REF;
            else if (op == 0x33) kind = JC_EL_BYTE;
            else if (op == 0x34) kind = JC_EL_CHAR;
            else if (op == 0x35) kind = JC_EL_SHORT;
            int64_t v = jc_arr_load((void *)(intptr_t)arr, idx, kind);
            dyn_push0(stack, &spv, stack_cap, v);
            if (op == 0x2f || op == 0x31) dyn_push0(stack, &spv, stack_cap, 0);
            break;
          }
          case 0x36: case 0x38: case 0x3a: {
            uint8_t idx = m->code[pc++]; locals[idx] = dyn_pop0(stack, &spv); break;
          }
          case 0x37: case 0x39: {
            uint8_t idx = m->code[pc++];
            int64_t v = dyn_pop_cat2(stack, &spv);
            locals[idx] = v;
            break;
          }
          case 0x3b: case 0x3c: case 0x3d: case 0x3e:
            locals[op - 0x3b] = dyn_pop0(stack, &spv); break;
          case 0x3f: case 0x40: case 0x41: case 0x42: {
            int64_t v = dyn_pop_cat2(stack, &spv);
            locals[op - 0x3f] = v; break;
          }
          case 0x43: case 0x44: case 0x45: case 0x46:
            locals[op - 0x43] = dyn_pop0(stack, &spv); break;
          case 0x47: case 0x48: case 0x49: case 0x4a: {
            int64_t v = dyn_pop_cat2(stack, &spv);
            locals[op - 0x47] = v; break;
          }
          case 0x4b: case 0x4c: case 0x4d: case 0x4e:
            locals[op - 0x4b] = dyn_pop0(stack, &spv); break;
          case 0x4f: case 0x50: case 0x51: case 0x52: case 0x53:
          case 0x54: case 0x55: case 0x56: {
            int64_t val;
            if (op == 0x50 || op == 0x52) val = dyn_pop_cat2(stack, &spv);
            else val = dyn_pop0(stack, &spv);
            int32_t idx = dyn_pop_i32(stack, &spv);
            int64_t arr = dyn_pop0(stack, &spv);
            int32_t kind = JC_EL_INT;
            if (op == 0x4f) kind = JC_EL_INT;
            else if (op == 0x50) kind = JC_EL_LONG;
            else if (op == 0x51) kind = JC_EL_FLOAT;
            else if (op == 0x52) kind = JC_EL_DOUBLE;
            else if (op == 0x53) kind = JC_EL_REF;
            else if (op == 0x54) kind = JC_EL_BYTE;
            else if (op == 0x55) kind = JC_EL_CHAR;
            else if (op == 0x56) kind = JC_EL_SHORT;
            jc_arr_store((void *)(intptr_t)arr, idx, val, kind);
            break;
          }
          case 0x57: (void)dyn_pop0(stack, &spv); break;
          case 0x58: (void)dyn_pop0(stack, &spv); (void)dyn_pop0(stack, &spv); break;
          case 0x59: {
            int64_t v = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v);
            dyn_push0(stack, &spv, stack_cap, v);
            break;
          }
          case 0x5a: { /* dup_x1 */
            int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v1);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            break;
          }
          case 0x5b: { /* dup_x2 */
            int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv), v3 = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v1);
            dyn_push0(stack, &spv, stack_cap, v3);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            break;
          }
          case 0x5c: { /* dup2 */
            int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            break;
          }
          case 0x5d: { /* dup2_x1 */
            int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv), v3 = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            dyn_push0(stack, &spv, stack_cap, v3);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            break;
          }
          case 0x5e: { /* dup2_x2 */
            int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
            int64_t v3 = dyn_pop0(stack, &spv), v4 = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            dyn_push0(stack, &spv, stack_cap, v4);
            dyn_push0(stack, &spv, stack_cap, v3);
            dyn_push0(stack, &spv, stack_cap, v2);
            dyn_push0(stack, &spv, stack_cap, v1);
            break;
          }
          case 0x5f: {
            int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, v1);
            dyn_push0(stack, &spv, stack_cap, v2);
            break;
          }
          case 0x60: case 0x64: case 0x68: case 0x6c: case 0x70:
          case 0x78: case 0x7a: case 0x7c: case 0x7e: case 0x80: case 0x82: {
            int32_t b = dyn_pop_i32(stack, &spv), a = dyn_pop_i32(stack, &spv);
            int32_t r = 0;
            switch (op) {
              case 0x60: r = a + b; break;
              case 0x64: r = a - b; break;
              case 0x68: r = a * b; break;
              case 0x6c: r = (int32_t)jc_idiv(a, b); break;
              case 0x70: r = (int32_t)jc_irem(a, b); break;
              case 0x78: r = (int32_t)((uint32_t)a << (b & 31)); break;
              case 0x7a: r = a >> (b & 31); break;
              case 0x7c: r = (int32_t)((uint32_t)a >> (b & 31)); break;
              case 0x7e: r = a & b; break;
              case 0x80: r = a | b; break;
              case 0x82: r = a ^ b; break;
            }
            dyn_push0(stack, &spv, stack_cap, (int64_t)r);
            break;
          }
          case 0x61: case 0x65: case 0x69: case 0x6d: case 0x71:
          case 0x79: case 0x7b: case 0x7d: case 0x7f: case 0x81: case 0x83: {
            int64_t b = dyn_pop_cat2(stack, &spv), a = dyn_pop_cat2(stack, &spv);
            int64_t r = 0;
            switch (op) {
              case 0x61: r = (int64_t)((uint64_t)a + (uint64_t)b); break;
              case 0x65: r = (int64_t)((uint64_t)a - (uint64_t)b); break;
              case 0x69: r = (int64_t)((uint64_t)a * (uint64_t)b); break;
              case 0x6d: r = jc_ldiv(a, b); break;
              case 0x71: r = jc_lrem(a, b); break;
              case 0x79: r = (int64_t)((uint64_t)a << (b & 63)); break;
              case 0x7b: r = a >> (b & 63); break;
              case 0x7d: r = (int64_t)((uint64_t)a >> (b & 63)); break;
              case 0x7f: r = a & b; break;
              case 0x81: r = a | b; break;
              case 0x83: r = a ^ b; break;
            }
            dyn_push0(stack, &spv, stack_cap, r);
            dyn_push0(stack, &spv, stack_cap, 0);
            break;
          }
          case 0x62: case 0x66: case 0x6a: case 0x6e: case 0x72: {
            int64_t bb = dyn_pop0(stack, &spv), ab = dyn_pop0(stack, &spv);
            float a, b, r;
            uint32_t ua = (uint32_t)ab, ub = (uint32_t)bb;
            memcpy(&a, &ua, 4); memcpy(&b, &ub, 4);
            if (op == 0x62) r = a + b;
            else if (op == 0x66) r = a - b;
            else if (op == 0x6a) r = a * b;
            else if (op == 0x6e) r = a / b;
            else r = fmodf(a, b);
            uint32_t ur; memcpy(&ur, &r, 4);
            dyn_push0(stack, &spv, stack_cap, (int64_t)ur);
            break;
          }
          case 0x63: case 0x67: case 0x6b: case 0x6f: case 0x73: {
            int64_t bb = dyn_pop_cat2(stack, &spv), ab = dyn_pop_cat2(stack, &spv);
            double a, b, r;
            memcpy(&a, &ab, 8); memcpy(&b, &bb, 8);
            if (op == 0x63) r = a + b;
            else if (op == 0x67) r = a - b;
            else if (op == 0x6b) r = a * b;
            else if (op == 0x6f) r = a / b;
            else r = fmod(a, b);
            int64_t bits; memcpy(&bits, &r, 8);
            dyn_push0(stack, &spv, stack_cap, bits);
            dyn_push0(stack, &spv, stack_cap, 0);
            break;
          }
          case 0x74: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(-a)); break; }
          case 0x75: { int64_t a = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(-(uint64_t)a)); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x76: { int64_t ab = dyn_pop0(stack, &spv); uint32_t u = (uint32_t)ab ^ 0x80000000u; dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
          case 0x77: { int64_t ab = dyn_pop_cat2(stack, &spv); ab ^= (int64_t)0x8000000000000000ULL; dyn_push0(stack, &spv, stack_cap, ab); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x84: { /* iinc */
            uint8_t idx = m->code[pc++];
            int8_t d = (int8_t)m->code[pc++];
            locals[idx] = (int64_t)((int32_t)locals[idx] + d);
            break;
          }
          case 0x85: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)a); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x86: { int32_t a = dyn_pop_i32(stack, &spv); float f = (float)a; uint32_t u; memcpy(&u, &f, 4); dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
          case 0x87: { int32_t a = dyn_pop_i32(stack, &spv); double d = (double)a; int64_t bits; memcpy(&bits, &d, 8); dyn_push0(stack, &spv, stack_cap, bits); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x88: { int64_t a = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(int32_t)a); break; }
          case 0x89: { int64_t a = dyn_pop_cat2(stack, &spv); float f = (float)a; uint32_t u; memcpy(&u, &f, 4); dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
          case 0x8a: { int64_t a = dyn_pop_cat2(stack, &spv); double d = (double)a; int64_t bits; memcpy(&bits, &d, 8); dyn_push0(stack, &spv, stack_cap, bits); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x8b: { int64_t ab = dyn_pop0(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_f2i(ab)); break; }
          case 0x8c: { int64_t ab = dyn_pop0(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_f2l(ab)); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x8d: { int64_t ab = dyn_pop0(stack, &spv); float f; uint32_t u = (uint32_t)ab; memcpy(&f, &u, 4); double d = (double)f; int64_t bits; memcpy(&bits, &d, 8); dyn_push0(stack, &spv, stack_cap, bits); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x8e: { int64_t ab = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_d2i(ab)); break; }
          case 0x8f: { int64_t ab = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_d2l(ab)); dyn_push0(stack, &spv, stack_cap, 0); break; }
          case 0x90: { int64_t ab = dyn_pop_cat2(stack, &spv); double d; memcpy(&d, &ab, 8); float f = (float)d; uint32_t u; memcpy(&u, &f, 4); dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
          case 0x91: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(int8_t)a); break; }
          case 0x92: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(uint16_t)a); break; }
          case 0x93: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(int16_t)a); break; }
          case 0x94: {
            int64_t b = dyn_pop_cat2(stack, &spv), a = dyn_pop_cat2(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, a > b ? 1 : (a < b ? -1 : 0));
            break;
          }
          case 0x95: case 0x96: {
            int64_t bb = dyn_pop0(stack, &spv), ab = dyn_pop0(stack, &spv);
            float a, b; uint32_t ua = (uint32_t)ab, ub = (uint32_t)bb;
            memcpy(&a, &ua, 4); memcpy(&b, &ub, 4);
            int32_t r;
            if (isnan(a) || isnan(b)) r = (op == 0x96) ? 1 : -1;
            else r = a > b ? 1 : (a < b ? -1 : 0);
            dyn_push0(stack, &spv, stack_cap, r);
            break;
          }
          case 0x97: case 0x98: {
            int64_t bb = dyn_pop_cat2(stack, &spv), ab = dyn_pop_cat2(stack, &spv);
            double a, b; memcpy(&a, &ab, 8); memcpy(&b, &bb, 8);
            int32_t r;
            if (isnan(a) || isnan(b)) r = (op == 0x98) ? 1 : -1;
            else r = a > b ? 1 : (a < b ? -1 : 0);
            dyn_push0(stack, &spv, stack_cap, r);
            break;
          }
          case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e: {
            int16_t off = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]); pc += 2;
            int32_t a = dyn_pop_i32(stack, &spv);
            int32_t take = 0;
            switch (op) {
              case 0x99: take = a == 0; break; case 0x9a: take = a != 0; break;
              case 0x9b: take = a < 0; break; case 0x9c: take = a >= 0; break;
              case 0x9d: take = a > 0; break; case 0x9e: take = a <= 0; break;
            }
            if (take) pc = op_pc + off;
            break;
          }
          case 0x9f: case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: {
            int16_t off = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]); pc += 2;
            int32_t b = dyn_pop_i32(stack, &spv), a = dyn_pop_i32(stack, &spv);
            int32_t take = 0;
            switch (op) {
              case 0x9f: take = a == b; break; case 0xa0: take = a != b; break;
              case 0xa1: take = a < b; break; case 0xa2: take = a >= b; break;
              case 0xa3: take = a > b; break; case 0xa4: take = a <= b; break;
            }
            if (take) pc = op_pc + off;
            break;
          }
          case 0xa5: case 0xa6: {
            int16_t off = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]); pc += 2;
            int64_t b = dyn_pop0(stack, &spv), a = dyn_pop0(stack, &spv);
            int32_t take = (op == 0xa5) ? (a == b) : (a != b);
            if (take) pc = op_pc + off;
            break;
          }
          case 0xa7: {
            int16_t off = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]); pc += 2;
            pc = op_pc + off;
            break;
          }
          case 0xc8: {
            int32_t off = (int32_t)(((uint32_t)m->code[pc] << 24) | ((uint32_t)m->code[pc + 1] << 16) |
                                    ((uint32_t)m->code[pc + 2] << 8) | m->code[pc + 3]);
            pc += 4;
            pc = op_pc + off;
            break;
          }
          case 0xaa: { /* tableswitch */
            int32_t p = pc;
            while ((p & 3) != 0) p++;
            int32_t def = (int32_t)(((uint32_t)m->code[p] << 24) | ((uint32_t)m->code[p + 1] << 16) |
                                    ((uint32_t)m->code[p + 2] << 8) | m->code[p + 3]);
            int32_t lo = (int32_t)(((uint32_t)m->code[p + 4] << 24) | ((uint32_t)m->code[p + 5] << 16) |
                                   ((uint32_t)m->code[p + 6] << 8) | m->code[p + 7]);
            int32_t hi = (int32_t)(((uint32_t)m->code[p + 8] << 24) | ((uint32_t)m->code[p + 9] << 16) |
                                   ((uint32_t)m->code[p + 10] << 8) | m->code[p + 11]);
            p += 12;
            int32_t key = dyn_pop_i32(stack, &spv);
            int32_t off = def;
            if (key >= lo && key <= hi) {
              int32_t i = p + (key - lo) * 4;
              off = (int32_t)(((uint32_t)m->code[i] << 24) | ((uint32_t)m->code[i + 1] << 16) |
                              ((uint32_t)m->code[i + 2] << 8) | m->code[i + 3]);
            }
            pc = op_pc + off;
            break;
          }
          case 0xab: { /* lookupswitch */
            int32_t p = pc;
            while ((p & 3) != 0) p++;
            int32_t def = (int32_t)(((uint32_t)m->code[p] << 24) | ((uint32_t)m->code[p + 1] << 16) |
                                    ((uint32_t)m->code[p + 2] << 8) | m->code[p + 3]);
            int32_t npairs = (int32_t)(((uint32_t)m->code[p + 4] << 24) | ((uint32_t)m->code[p + 5] << 16) |
                                       ((uint32_t)m->code[p + 6] << 8) | m->code[p + 7]);
            p += 8;
            int32_t key = dyn_pop_i32(stack, &spv);
            int32_t off = def;
            for (int32_t i = 0; i < npairs; i++) {
              int32_t k = (int32_t)(((uint32_t)m->code[p] << 24) | ((uint32_t)m->code[p + 1] << 16) |
                                    ((uint32_t)m->code[p + 2] << 8) | m->code[p + 3]);
              int32_t o = (int32_t)(((uint32_t)m->code[p + 4] << 24) | ((uint32_t)m->code[p + 5] << 16) |
                                    ((uint32_t)m->code[p + 6] << 8) | m->code[p + 7]);
              p += 8;
              if (k == key) { off = o; break; }
            }
            pc = op_pc + off;
            break;
          }
          case 0xac: case 0xad: case 0xae: case 0xaf: case 0xb0: {
            if (op == 0xad || op == 0xaf) retval = dyn_pop_cat2(stack, &spv);
            else retval = dyn_pop0(stack, &spv);
            done = 1;
            break;
          }
          case 0xb1: retval = 0; done = 1; break;
          case 0xb2: case 0xb3: case 0xb4: case 0xb5: {
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            JcDynClass *curinfo = m->owner_info;
            const char *fo, *fn, *fd;
            cp_member(curinfo, idx, &fo, &fn, &fd);
            if (op == 0xb2 && strcmp(fo, "java/lang/invoke/MethodHandles$Lookup$ClassOption") == 0) {
              if (strcmp(fn, "NESTMATE") == 0) {
                dyn_push0(stack, &spv, stack_cap, jc_lookup_class_option(0));
                break;
              }
              if (strcmp(fn, "STRONG") == 0) {
                dyn_push0(stack, &spv, stack_cap, jc_lookup_class_option(1));
                break;
              }
            }
            jc_class *fcls = dyn_resolve_class_name(curinfo, fo);
            if ((op == 0xb2 || op == 0xb3) && strcmp(fo, "java/lang/System") == 0) {
              if (op == 0xb2) {
                if (strcmp(fn, "out") == 0) { dyn_push0(stack, &spv, stack_cap, jc_system_out()); break; }
                if (strcmp(fn, "err") == 0) { dyn_push0(stack, &spv, stack_cap, jc_system_err()); break; }
                if (strcmp(fn, "in") == 0) { dyn_push0(stack, &spv, stack_cap, jc_system_in()); break; }
              }
            }
            jc_class *decl = NULL;
            int32_t is_static = 0, off = 0, access = 0;
            int64_t addr = 0;
            const char *fdesc = NULL;
            if (!jc_reflect_field_lookup_decl(fcls, fn, 1, &decl, &is_static, &off, &addr,
                                              &fdesc, &access) ||
                (fdesc != NULL && strcmp(fdesc, fd) != 0)) {
              char msg[512];
              snprintf(msg, sizeof msg, "%s.%s:%s", fo, fn, fd);
              dyn_throw("java/lang/NoSuchFieldError", msg);
            }
            if (op == 0xb2 || op == 0xb3) jc_ensure_class(decl != NULL ? decl : fcls);
            int32_t put = (op == 0xb3 || op == 0xb5);
            int64_t val = 0;
            int64_t base = 0;
            if (put) {
              val = dyn_pop0(stack, &spv);
              val = norm_desc(fd[0], val);
            }
            if (op == 0xb4 || op == 0xb5) base = dyn_pop0(stack, &spv);
            if ((op == 0xb4 || op == 0xb5) && base == 0)
              dyn_throw("java/lang/NullPointerException", "null field access");
            if (is_static) {
              int is_ref = fd[0] == 'L' || fd[0] == '[';
              if (put) {
                if (is_ref) jc_static_put_in_ref(decl != NULL ? decl : fcls, (void *)(intptr_t)addr, val);
                else jc_static_put_in(decl != NULL ? decl : fcls, (void *)(intptr_t)addr, val);
              } else {
                if (is_ref) val = jc_static_get_in_ref(decl != NULL ? decl : fcls, (void *)(intptr_t)addr);
                else val = jc_static_get_in(decl != NULL ? decl : fcls, (void *)(intptr_t)addr);
                val = norm_desc(fd[0], val);
                dyn_push0(stack, &spv, stack_cap, val);
                if (fd[0] == 'J' || fd[0] == 'D') dyn_push0(stack, &spv, stack_cap, 0);
              }
            } else {
              char *p = (char *)(intptr_t)base + off;
              if (put) {
                *(int64_t *)p = val;
              } else {
                val = *(int64_t *)p;
                val = norm_desc(fd[0], val);
                dyn_push0(stack, &spv, stack_cap, val);
                if (fd[0] == 'J' || fd[0] == 'D') dyn_push0(stack, &spv, stack_cap, 0);
              }
            }
            break;
          }
          case 0xb6: case 0xb7: case 0xb8: case 0xb9: {
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            if (op == 0xb9) pc += 2; /* count + zero */
            JcDynClass *curinfo = m->owner_info;
            const char *mo, *mn, *md;
            cp_member(curinfo, idx, &mo, &mn, &md);
            char mk[64];
            int32_t mnp = 0;
            char rk = dyn_desc_params(md, mk, 64, &mnp);
            int64_t callargs[DYN_MAX_ARGS];
            int64_t jargs[64];
            for (int32_t i = mnp - 1; i >= 0; i--) {
              if (mk[i] == 'J' || mk[i] == 'D') jargs[i] = dyn_pop_cat2(stack, &spv);
              else jargs[i] = dyn_pop0(stack, &spv);
            }
            int32_t ca = 0;
            if (op != 0xb8) callargs[ca++] = dyn_pop0(stack, &spv);
            for (int32_t i = 0; i < mnp; i++) callargs[ca++] = jargs[i];
            int32_t found = 0;
            if ((op == 0xb6 || op == 0xb9) && ca > 0 && callargs[0] != 0 &&
                m->site_prof != NULL) {
              dyn_site_record(&m->site_prof[op_pc], jc_class_of(callargs[0]));
            }
            int64_t r = dyn_invoke(curinfo, op, idx, callargs, ca, &found);
            if (!found) dyn_throw("java/lang/NoSuchMethodError", mn);
            dyn_push_ret(stack, &spv, stack_cap, rk, r);
            break;
          }
          case 0xba: { /* invokedynamic */
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 4; /* two reserved bytes */
            JcDynClass *curinfo = m->owner_info;
            if (idx == 0 || idx >= curinfo->cp_count || curinfo->cp[idx].tag != 18)
              dyn_format_error("Bad invokedynamic index");
            DynCp *e = &curinfo->cp[idx];
            uint16_t bsm_idx = e->a;
            const char *iname, *idesc;
            name_and_type(curinfo, e->b, &iname, &idesc);
            if (bsm_idx >= curinfo->bsm_count) dyn_format_error("Bad bootstrap index");
            DynBsm *bsm = &curinfo->bsms[bsm_idx];
            if (bsm->handle == 0 || bsm->handle >= curinfo->cp_count ||
                curinfo->cp[bsm->handle].tag != 15)
              dyn_format_error("Bad bootstrap handle");
            DynCp *mh = &curinfo->cp[bsm->handle];
            const char *bo, *bn, *bd;
            cp_member(curinfo, mh->b, &bo, &bn, &bd);
            char ik[64];
            int32_t inp = 0;
            char irk = dyn_desc_params(idesc, ik, 64, &inp);
            int64_t jargs[64];
            for (int32_t i = inp - 1; i >= 0; i--) {
              if (ik[i] == 'J' || ik[i] == 'D') jargs[i] = dyn_pop_cat2(stack, &spv);
              else jargs[i] = dyn_pop0(stack, &spv);
            }
            if (strcmp(bo, "java/lang/invoke/LambdaMetafactory") == 0) {
              DynLambdaSite *site = (DynLambdaSite *)(intptr_t)e->cache;
              if (site == NULL) {
                site = dyn_make_lambda_site(curinfo, iname, idesc, bsm);
                e->cache = (int64_t)(intptr_t)site;
              }
              jc_object *lo = (jc_object *)jc_alloc(site->cls);
              if (lo == NULL) dyn_throw("java/lang/OutOfMemoryError", "Java heap space");
              memset((char *)lo + 8, 0, 8);
              DynLambdaInstance *inst = (DynLambdaInstance *)GC_MALLOC(sizeof(DynLambdaInstance));
              memset(inst, 0, sizeof *inst);
              inst->site = site;
              for (int32_t i = 0; i < site->cap_count && i < inp; i++) inst->captures[i] = jargs[i];
              *(DynLambdaInstance **)((char *)lo + 8) = inst;
              dyn_push_ret(stack, &spv, stack_cap, irk, (int64_t)(intptr_t)lo);
            } else if (strcmp(bo, "java/lang/invoke/StringConcatFactory") == 0) {
              int64_t sb = jc_sb_new();
              if (strcmp(bn, "makeConcatWithConstants") == 0 && bsm->argc > 0) {
                uint16_t ridx = bsm->args[0];
                const char *recipe = "";
                if (ridx != 0 && ridx < curinfo->cp_count) {
                  DynCp *re = &curinfo->cp[ridx];
                  if (re->tag == 8) recipe = cp_utf8(curinfo, re->a);
                  else if (re->tag == 1) recipe = re->utf8;
                }
                int32_t ai = 0;
                for (const char *rp = recipe; rp != NULL && *rp != 0;) {
                  unsigned char c = (unsigned char)*rp++;
                  if (c == 0x01 || c == 0x02) {
                    if (ai < inp) {
                      char k = ik[ai];
                      int64_t v = jargs[ai];
                      if (k == 'L') jc_sb_append_obj(sb, v);
                      else if (k == 'I' || k == 'S' || k == 'B' || k == 'Z') jc_sb_append_int(sb, (int32_t)v);
                      else if (k == 'C') jc_sb_append_char(sb, (int32_t)v);
                      else if (k == 'J') jc_sb_append_long(sb, v);
                      else if (k == 'F') jc_sb_append_float(sb, v);
                      else if (k == 'D') jc_sb_append_double(sb, v);
                      ai++;
                    }
                  } else {
                    /* Recipe characters are unsigned UTF-16 code units encoded
                       as (possibly multi-byte) UTF-8 in the class file. */
                    uint32_t cp = c;
                    if (c >= 0xF0) {
                      cp = (uint32_t)(c & 0x07) << 18;
                      cp |= (uint32_t)((unsigned char)*rp++ & 0x3F) << 12;
                      cp |= (uint32_t)((unsigned char)*rp++ & 0x3F) << 6;
                      cp |= (uint32_t)((unsigned char)*rp++ & 0x3F);
                    } else if (c >= 0xE0) {
                      cp = (uint32_t)(c & 0x0F) << 12;
                      cp |= (uint32_t)((unsigned char)*rp++ & 0x3F) << 6;
                      cp |= (uint32_t)((unsigned char)*rp++ & 0x3F);
                    } else if (c >= 0xC0) {
                      cp = (uint32_t)(c & 0x1F) << 6;
                      cp |= (uint32_t)((unsigned char)*rp++ & 0x3F);
                    }
                    if (cp >= 0x10000) {
                      cp -= 0x10000;
                      jc_sb_append_char(sb, (int32_t)(0xD800 + (cp >> 10)));
                      jc_sb_append_char(sb, (int32_t)(0xDC00 + (cp & 0x3FF)));
                    } else {
                      jc_sb_append_char(sb, (int32_t)cp);
                    }
                  }
                }
              } else {
                for (int32_t i = 0; i < inp; i++) {
                  char k = ik[i];
                  int64_t v = jargs[i];
                  if (k == 'L') jc_sb_append_obj(sb, v);
                  else if (k == 'I' || k == 'S' || k == 'B' || k == 'Z') jc_sb_append_int(sb, (int32_t)v);
                  else if (k == 'C') jc_sb_append_char(sb, (int32_t)v);
                  else if (k == 'J') jc_sb_append_long(sb, v);
                  else if (k == 'F') jc_sb_append_float(sb, v);
                  else if (k == 'D') jc_sb_append_double(sb, v);
                }
              }
              int64_t res = jc_sb_to_string(sb);
              dyn_push_ret(stack, &spv, stack_cap, irk, res);
            } else {
              int64_t res = dyn_invoke_custom_indy(curinfo, idx, iname, idesc, jargs, inp);
              dyn_push_ret(stack, &spv, stack_cap, irk, res);
            }
            break;
          }
          case 0xbb: { /* new */
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            JcDynClass *curinfo = m->owner_info;
            const char *cn = cp_class_name(curinfo, idx);
            jc_class *ck = dyn_resolve_class_name(curinfo, cn);
            jc_ensure_class(ck);
            jc_object *o = (jc_object *)jc_alloc(ck);
            if (o == NULL) dyn_throw("java/lang/OutOfMemoryError", "Java heap space");
            memset((char *)o + 8, 0, (size_t)(ck->size > 8 ? ck->size - 8 : 8));
            dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)o);
            break;
          }
          case 0xbc: { /* newarray */
            uint8_t atype = m->code[pc++];
            const char *adesc = "[I";
            int32_t esz = 4;
            switch (atype) {
              case 4: adesc = "[Z"; esz = 1; break;
              case 5: adesc = "[C"; esz = 2; break;
              case 6: adesc = "[F"; esz = 4; break;
              case 7: adesc = "[D"; esz = 8; break;
              case 8: adesc = "[B"; esz = 1; break;
              case 9: adesc = "[S"; esz = 2; break;
              case 10: adesc = "[I"; esz = 4; break;
              case 11: adesc = "[J"; esz = 8; break;
            }
            int32_t len = dyn_pop_i32(stack, &spv);
            JcDynClass *curinfo = dyn_info_for(m->cls);
            jc_class *ak = dyn_get_array_class(curinfo != NULL ? curinfo->loader : 0, adesc);
            jc_array *a = (jc_array *)jc_newarray(ak, len, esz);
            dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)a);
            break;
          }
          case 0xbd: { /* anewarray */
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            JcDynClass *curinfo = m->owner_info;
            const char *cn = cp_class_name(curinfo, idx);
            char adesc[512];
            if (cn[0] == '[') snprintf(adesc, sizeof adesc, "[%s", cn);
            else snprintf(adesc, sizeof adesc, "[L%s;", cn);
            jc_class *ak = dyn_get_array_class(curinfo != NULL ? curinfo->loader : 0, adesc);
            int32_t len = dyn_pop_i32(stack, &spv);
            jc_array *a = (jc_array *)jc_newarray(ak, len, 8);
            dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)a);
            break;
          }
          case 0xbe: { /* arraylength */
            int64_t arr = dyn_pop0(stack, &spv);
            if (arr == 0) dyn_throw("java/lang/NullPointerException", "array length");
            dyn_push0(stack, &spv, stack_cap, ((jc_array *)(intptr_t)arr)->length);
            break;
          }
          case 0xbf: { /* athrow */
            int64_t exc = dyn_pop0(stack, &spv);
            if (exc == 0) dyn_throw("java/lang/NullPointerException", "throw null");
            jc_throw(exc);
            break;
          }
          case 0xc0: { /* checkcast */
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            JcDynClass *curinfo = m->owner_info;
            jc_class *ck = dyn_resolve_class_name(curinfo, cp_class_name(curinfo, idx));
            int64_t v = dyn_pop0(stack, &spv);
            v = jc_checkcast(v, ck);
            dyn_push0(stack, &spv, stack_cap, v);
            break;
          }
          case 0xc1: { /* instanceof */
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            JcDynClass *curinfo = m->owner_info;
            jc_class *ck = dyn_resolve_class_name(curinfo, cp_class_name(curinfo, idx));
            int64_t v = dyn_pop0(stack, &spv);
            dyn_push0(stack, &spv, stack_cap, jc_instanceof(v, ck) ? 1 : 0);
            break;
          }
          case 0xc2: { int64_t o = dyn_pop0(stack, &spv); jc_monitor_enter(o); break; }
          case 0xc3: { int64_t o = dyn_pop0(stack, &spv); jc_monitor_exit(o); break; }
          case 0xc4: { /* wide */
            uint8_t wop = m->code[pc++];
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            pc += 2;
            if (wop == 0x84) {
              int16_t d = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]);
              pc += 2;
              locals[idx] = (int64_t)((int32_t)locals[idx] + d);
            } else if (wop == 0x15 || wop == 0x17 || wop == 0x19) {
              dyn_push0(stack, &spv, stack_cap, locals[idx]);
            } else if (wop == 0x16 || wop == 0x18) {
              dyn_push0(stack, &spv, stack_cap, locals[idx]);
              dyn_push0(stack, &spv, stack_cap, 0);
            } else if (wop == 0x36 || wop == 0x38 || wop == 0x3a) {
              locals[idx] = dyn_pop0(stack, &spv);
            } else if (wop == 0x37 || wop == 0x39) {
              locals[idx] = dyn_pop_cat2(stack, &spv);
            } else {
              dyn_throw("java/lang/UnsupportedOperationException", "wide opcode");
            }
            break;
          }
          case 0xc5: { /* multianewarray */
            uint16_t idx = (uint16_t)((m->code[pc] << 8) | m->code[pc + 1]);
            uint8_t dims = m->code[pc + 2];
            pc += 3;
            JcDynClass *curinfo = m->owner_info;
            jc_class *ak = dyn_resolve_class_name(curinfo, cp_class_name(curinfo, idx));
            int32_t lens[32];
            for (int32_t i = dims - 1; i >= 0; i--) lens[i] = dyn_pop_i32(stack, &spv);
            void *a = jc_multianewarray(ak, dims, lens);
            dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)a);
            break;
          }
          case 0xc6: case 0xc7: {
            int16_t off = (int16_t)((m->code[pc] << 8) | m->code[pc + 1]); pc += 2;
            int64_t v = dyn_pop0(stack, &spv);
            int32_t take = (op == 0xc6) ? (v == 0) : (v != 0);
            if (take) pc = op_pc + off;
            break;
          }
          default: {
            char msg[128];
            snprintf(msg, sizeof msg, "unsupported bytecode opcode 0x%02x", (unsigned)op);
            dyn_throw("java/lang/UnsupportedOperationException", msg);
          }
        }
        dyn_bounds(stack, spv, stack_cap);
        sp = spv;
        if ((op >= 0x99 && op <= 0xa8) || op == 0xc6 || op == 0xc7 ||
            op == 0xc8 || op == 0xaa || op == 0xab) {
          if (pc >= 0 && pc < m->code_len && pc <= op_pc) {
            JcDynProgram *np = dyn_tier_on_backedge(m);
            if (np != NULL && np->pc_to_ip[pc] >= 0) {
              prog = np;
              ip = np->pc_to_ip[pc];
              goto tier1_loop;
            }
          }
        }
      }
      jc_frame_pop();
      jc_method_leave(prev_loader);
#ifdef JC_DEBUG
      if (jc_jvmti_active())
        jc_jvmti_method_exit(m->cls, m->name, m->desc, retval);
#endif
      return retval;
      }
    tier1_loop:
      {
        JcDynProgram *p = (JcDynProgram *)prog;
        JcDynClass *curinfo = p->info;
        while (!done) {
          if (ip < 0 || ip >= p->count) {
            jc_frame_pop();
            jc_method_leave(prev_loader);
            dyn_throw("java/lang/InternalError", "bytecode pc out of bounds");
          }
          JcDynInstr *in = &p->instrs[ip];
          last_pc = in->pc;
#ifdef JC_DEBUG
          if (jc_jvmti_active())
            jc_jvmti_before_pc(m->cls, m->name, m->desc, in->pc, locals, max_locals);
#endif
          uint8_t op = in->op;
          int32_t spv = sp;
          switch (op) {
            case 0x00: break;
            case 0x01: dyn_push0(stack, &spv, stack_cap, 0); break;
            case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08:
              dyn_push0(stack, &spv, stack_cap, (int64_t)(op - 0x03)); break;
            case 0x09: case 0x0a:
              dyn_push0(stack, &spv, stack_cap, (int64_t)(op - 0x09)); dyn_push0(stack, &spv, stack_cap, 0); break;
            case 0x0b: case 0x0c: case 0x0d: {
              uint32_t bits = 0;
              if (op == 0x0c) bits = 0x3f800000u;
              else if (op == 0x0d) bits = 0x40000000u;
              dyn_push0(stack, &spv, stack_cap, (int64_t)bits);
              break;
            }
            case 0x0e: case 0x0f: {
              uint64_t bits = (op == 0x0e) ? 0 : 0x3ff0000000000000ULL;
              dyn_push0(stack, &spv, stack_cap, (int64_t)bits); dyn_push0(stack, &spv, stack_cap, 0); break;
            }
            case 0x10: case 0x11:
              dyn_push0(stack, &spv, stack_cap, (int64_t)in->a); break;
            case 0x12: case 0x13: case 0x14: {
              uint16_t idx = in->cp_idx;
              if (idx == 0 || idx >= curinfo->cp_count) dyn_format_error("Bad ldc index");
              DynCp *e = &curinfo->cp[idx];
              if (e->tag == 3) dyn_push0(stack, &spv, stack_cap, (int64_t)e->i32);
              else if (e->tag == 4) dyn_push0(stack, &spv, stack_cap, (int64_t)(uint32_t)e->i32);
              else if (e->tag == 5) { dyn_push0(stack, &spv, stack_cap, e->i64); dyn_push0(stack, &spv, stack_cap, 0); }
              else if (e->tag == 6) { dyn_push0(stack, &spv, stack_cap, e->i64); dyn_push0(stack, &spv, stack_cap, 0); }
              else if (e->tag == 7) {
                if (e->cache == 0) e->cache = (int64_t)(intptr_t)dyn_resolve_class_name(curinfo, cp_class_name(curinfo, idx));
                dyn_push0(stack, &spv, stack_cap, e->cache);
              } else if (e->tag == 8) {
                if (e->cache == 0) e->cache = dyn_str(cp_utf8(curinfo, e->a));
                dyn_push0(stack, &spv, stack_cap, e->cache);
              } else if (e->tag == 16) {
                if (e->cache == 0) {
                  const char *d = cp_utf8(curinfo, e->a);
                  e->cache = jc_mt_from_desc(dyn_str(d), curinfo->loader);
                }
                dyn_push0(stack, &spv, stack_cap, e->cache);
              } else if (e->tag == 15) {
                if (e->cache == 0) {
                  const char *ro, *rn, *rd;
                  cp_member(curinfo, e->b, &ro, &rn, &rd);
                  jc_class *rk = dyn_resolve_class_name(curinfo, ro);
                  e->cache = jc_mh_link_const(e->mhkind, (int64_t)(intptr_t)rk,
                                              dyn_str(rn), dyn_str(rd), m->cls);
                }
                dyn_push0(stack, &spv, stack_cap, e->cache);
              } else if (e->tag == 17) {
                int64_t v = dyn_resolve_condy(curinfo, idx);
                const char *cn = NULL, *cd = NULL;
                name_and_type(curinfo, e->b, &cn, &cd);
                dyn_push0(stack, &spv, stack_cap, v);
                if (cd != NULL && (cd[0] == 'J' || cd[0] == 'D'))
                  dyn_push0(stack, &spv, stack_cap, 0);
              } else {
                dyn_throw("java/lang/UnsupportedOperationException", "unsupported ldc constant");
              }
              break;
            }
            case 0x15: case 0x17: case 0x19:
              dyn_push0(stack, &spv, stack_cap, locals[in->a]); break;
            case 0x16: case 0x18:
              dyn_push0(stack, &spv, stack_cap, locals[in->a]);
              dyn_push0(stack, &spv, stack_cap, 0);
              break;
            case 0x1a: case 0x1b: case 0x1c: case 0x1d:
              dyn_push0(stack, &spv, stack_cap, locals[op - 0x1a]); break;
            case 0x1e: case 0x1f: case 0x20: case 0x21:
              dyn_push0(stack, &spv, stack_cap, locals[op - 0x1e]);
              dyn_push0(stack, &spv, stack_cap, 0); break;
            case 0x22: case 0x23: case 0x24: case 0x25:
              dyn_push0(stack, &spv, stack_cap, locals[op - 0x22]); break;
            case 0x26: case 0x27: case 0x28: case 0x29:
              dyn_push0(stack, &spv, stack_cap, locals[op - 0x26]);
              dyn_push0(stack, &spv, stack_cap, 0); break;
            case 0x2a: case 0x2b: case 0x2c: case 0x2d:
              dyn_push0(stack, &spv, stack_cap, locals[op - 0x2a]); break;
            case 0x2e: case 0x2f: case 0x30: case 0x31: case 0x32:
            case 0x33: case 0x34: case 0x35: {
              int32_t idx = dyn_pop_i32(stack, &spv);
              int64_t arr = dyn_pop0(stack, &spv);
              int32_t kind = JC_EL_INT;
              if (op == 0x2f) kind = JC_EL_LONG;
              else if (op == 0x30) kind = JC_EL_FLOAT;
              else if (op == 0x31) kind = JC_EL_DOUBLE;
              else if (op == 0x32) kind = JC_EL_REF;
              else if (op == 0x33) kind = JC_EL_BYTE;
              else if (op == 0x34) kind = JC_EL_CHAR;
              else if (op == 0x35) kind = JC_EL_SHORT;
              int64_t v = jc_arr_load((void *)(intptr_t)arr, idx, kind);
              dyn_push0(stack, &spv, stack_cap, v);
              if (op == 0x2f || op == 0x31) dyn_push0(stack, &spv, stack_cap, 0);
              break;
            }
            case 0x36: case 0x38: case 0x3a:
              locals[in->a] = dyn_pop0(stack, &spv); break;
            case 0x37: case 0x39:
              locals[in->a] = dyn_pop_cat2(stack, &spv); break;
            case 0x3b: case 0x3c: case 0x3d: case 0x3e:
              locals[op - 0x3b] = dyn_pop0(stack, &spv); break;
            case 0x3f: case 0x40: case 0x41: case 0x42:
              locals[op - 0x3f] = dyn_pop_cat2(stack, &spv); break;
            case 0x43: case 0x44: case 0x45: case 0x46:
              locals[op - 0x43] = dyn_pop0(stack, &spv); break;
            case 0x47: case 0x48: case 0x49: case 0x4a:
              locals[op - 0x47] = dyn_pop_cat2(stack, &spv); break;
            case 0x4b: case 0x4c: case 0x4d: case 0x4e:
              locals[op - 0x4b] = dyn_pop0(stack, &spv); break;
            case 0x4f: case 0x50: case 0x51: case 0x52: case 0x53:
            case 0x54: case 0x55: case 0x56: {
              int64_t val;
              if (op == 0x50 || op == 0x52) val = dyn_pop_cat2(stack, &spv);
              else val = dyn_pop0(stack, &spv);
              int32_t idx = dyn_pop_i32(stack, &spv);
              int64_t arr = dyn_pop0(stack, &spv);
              int32_t kind = JC_EL_INT;
              if (op == 0x50) kind = JC_EL_LONG;
              else if (op == 0x51) kind = JC_EL_FLOAT;
              else if (op == 0x52) kind = JC_EL_DOUBLE;
              else if (op == 0x53) kind = JC_EL_REF;
              else if (op == 0x54) kind = JC_EL_BYTE;
              else if (op == 0x55) kind = JC_EL_CHAR;
              else if (op == 0x56) kind = JC_EL_SHORT;
              jc_arr_store((void *)(intptr_t)arr, idx, val, kind);
              break;
            }
            case 0x57: (void)dyn_pop0(stack, &spv); break;
            case 0x58: (void)dyn_pop0(stack, &spv); (void)dyn_pop0(stack, &spv); break;
            case 0x59: {
              int64_t v = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v);
              dyn_push0(stack, &spv, stack_cap, v);
              break;
            }
            case 0x5a: {
              int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v1);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              break;
            }
            case 0x5b: {
              int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv), v3 = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v1);
              dyn_push0(stack, &spv, stack_cap, v3);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              break;
            }
            case 0x5c: {
              int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              break;
            }
            case 0x5d: {
              int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv), v3 = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              dyn_push0(stack, &spv, stack_cap, v3);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              break;
            }
            case 0x5e: {
              int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
              int64_t v3 = dyn_pop0(stack, &spv), v4 = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              dyn_push0(stack, &spv, stack_cap, v4);
              dyn_push0(stack, &spv, stack_cap, v3);
              dyn_push0(stack, &spv, stack_cap, v2);
              dyn_push0(stack, &spv, stack_cap, v1);
              break;
            }
            case 0x5f: {
              int64_t v1 = dyn_pop0(stack, &spv), v2 = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, v1);
              dyn_push0(stack, &spv, stack_cap, v2);
              break;
            }
            case 0x60: case 0x64: case 0x68: case 0x6c: case 0x70:
            case 0x78: case 0x7a: case 0x7c: case 0x7e: case 0x80: case 0x82: {
              int32_t b = dyn_pop_i32(stack, &spv), a = dyn_pop_i32(stack, &spv);
              int32_t r = 0;
              switch (op) {
                case 0x60: r = a + b; break;
                case 0x64: r = a - b; break;
                case 0x68: r = a * b; break;
                case 0x6c: r = (int32_t)jc_idiv(a, b); break;
                case 0x70: r = (int32_t)jc_irem(a, b); break;
                case 0x78: r = (int32_t)((uint32_t)a << (b & 31)); break;
                case 0x7a: r = a >> (b & 31); break;
                case 0x7c: r = (int32_t)((uint32_t)a >> (b & 31)); break;
                case 0x7e: r = a & b; break;
                case 0x80: r = a | b; break;
                case 0x82: r = a ^ b; break;
              }
              dyn_push0(stack, &spv, stack_cap, (int64_t)r);
              break;
            }
            case 0x61: case 0x65: case 0x69: case 0x6d: case 0x71:
            case 0x79: case 0x7b: case 0x7d: case 0x7f: case 0x81: case 0x83: {
              int64_t b = dyn_pop_cat2(stack, &spv), a = dyn_pop_cat2(stack, &spv);
              int64_t r = 0;
              switch (op) {
                case 0x61: r = (int64_t)((uint64_t)a + (uint64_t)b); break;
                case 0x65: r = (int64_t)((uint64_t)a - (uint64_t)b); break;
                case 0x69: r = (int64_t)((uint64_t)a * (uint64_t)b); break;
                case 0x6d: r = jc_ldiv(a, b); break;
                case 0x71: r = jc_lrem(a, b); break;
                case 0x79: r = (int64_t)((uint64_t)a << (b & 63)); break;
                case 0x7b: r = a >> (b & 63); break;
                case 0x7d: r = (int64_t)((uint64_t)a >> (b & 63)); break;
                case 0x7f: r = a & b; break;
                case 0x81: r = a | b; break;
                case 0x83: r = a ^ b; break;
              }
              dyn_push0(stack, &spv, stack_cap, r);
              dyn_push0(stack, &spv, stack_cap, 0);
              break;
            }
            case 0x62: case 0x66: case 0x6a: case 0x6e: case 0x72: {
              int64_t bb = dyn_pop0(stack, &spv), ab = dyn_pop0(stack, &spv);
              float a, b, r;
              uint32_t ua = (uint32_t)ab, ub = (uint32_t)bb;
              memcpy(&a, &ua, 4); memcpy(&b, &ub, 4);
              if (op == 0x62) r = a + b;
              else if (op == 0x66) r = a - b;
              else if (op == 0x6a) r = a * b;
              else if (op == 0x6e) r = a / b;
              else r = fmodf(a, b);
              uint32_t ur; memcpy(&ur, &r, 4);
              dyn_push0(stack, &spv, stack_cap, (int64_t)ur);
              break;
            }
            case 0x63: case 0x67: case 0x6b: case 0x6f: case 0x73: {
              int64_t bb = dyn_pop_cat2(stack, &spv), ab = dyn_pop_cat2(stack, &spv);
              double a, b, r;
              memcpy(&a, &ab, 8); memcpy(&b, &bb, 8);
              if (op == 0x63) r = a + b;
              else if (op == 0x67) r = a - b;
              else if (op == 0x6b) r = a * b;
              else if (op == 0x6f) r = a / b;
              else r = fmod(a, b);
              int64_t bits; memcpy(&bits, &r, 8);
              dyn_push0(stack, &spv, stack_cap, bits);
              dyn_push0(stack, &spv, stack_cap, 0);
              break;
            }
            case 0x74: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(-a)); break; }
            case 0x75: { int64_t a = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(-(uint64_t)a)); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x76: { int64_t ab = dyn_pop0(stack, &spv); uint32_t u = (uint32_t)ab ^ 0x80000000u; dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
            case 0x77: { int64_t ab = dyn_pop_cat2(stack, &spv); ab ^= (int64_t)0x8000000000000000ULL; dyn_push0(stack, &spv, stack_cap, ab); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x84: locals[in->a] = (int64_t)((int32_t)locals[in->a] + in->b); break;
            case 0x85: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)a); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x86: { int32_t a = dyn_pop_i32(stack, &spv); float f = (float)a; uint32_t u; memcpy(&u, &f, 4); dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
            case 0x87: { int32_t a = dyn_pop_i32(stack, &spv); double d = (double)a; int64_t bits; memcpy(&bits, &d, 8); dyn_push0(stack, &spv, stack_cap, bits); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x88: { int64_t a = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(int32_t)a); break; }
            case 0x89: { int64_t a = dyn_pop_cat2(stack, &spv); float f = (float)a; uint32_t u; memcpy(&u, &f, 4); dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
            case 0x8a: { int64_t a = dyn_pop_cat2(stack, &spv); double d = (double)a; int64_t bits; memcpy(&bits, &d, 8); dyn_push0(stack, &spv, stack_cap, bits); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x8b: { int64_t ab = dyn_pop0(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_f2i(ab)); break; }
            case 0x8c: { int64_t ab = dyn_pop0(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_f2l(ab)); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x8d: { int64_t ab = dyn_pop0(stack, &spv); float f; uint32_t u = (uint32_t)ab; memcpy(&f, &u, 4); double d = (double)f; int64_t bits; memcpy(&bits, &d, 8); dyn_push0(stack, &spv, stack_cap, bits); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x8e: { int64_t ab = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_d2i(ab)); break; }
            case 0x8f: { int64_t ab = dyn_pop_cat2(stack, &spv); dyn_push0(stack, &spv, stack_cap, jc_d2l(ab)); dyn_push0(stack, &spv, stack_cap, 0); break; }
            case 0x90: { int64_t ab = dyn_pop_cat2(stack, &spv); double d; memcpy(&d, &ab, 8); float f = (float)d; uint32_t u; memcpy(&u, &f, 4); dyn_push0(stack, &spv, stack_cap, (int64_t)u); break; }
            case 0x91: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(int8_t)a); break; }
            case 0x92: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(uint16_t)a); break; }
            case 0x93: { int32_t a = dyn_pop_i32(stack, &spv); dyn_push0(stack, &spv, stack_cap, (int64_t)(int16_t)a); break; }
            case 0x94: {
              int64_t b = dyn_pop_cat2(stack, &spv), a = dyn_pop_cat2(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, a > b ? 1 : (a < b ? -1 : 0));
              break;
            }
            case 0x95: case 0x96: {
              int64_t bb = dyn_pop0(stack, &spv), ab = dyn_pop0(stack, &spv);
              float a, b; uint32_t ua = (uint32_t)ab, ub = (uint32_t)bb;
              memcpy(&a, &ua, 4); memcpy(&b, &ub, 4);
              int32_t r;
              if (isnan(a) || isnan(b)) r = (op == 0x96) ? 1 : -1;
              else r = a > b ? 1 : (a < b ? -1 : 0);
              dyn_push0(stack, &spv, stack_cap, r);
              break;
            }
            case 0x97: case 0x98: {
              int64_t bb = dyn_pop_cat2(stack, &spv), ab = dyn_pop_cat2(stack, &spv);
              double a, b; memcpy(&a, &ab, 8); memcpy(&b, &bb, 8);
              int32_t r;
              if (isnan(a) || isnan(b)) r = (op == 0x98) ? 1 : -1;
              else r = a > b ? 1 : (a < b ? -1 : 0);
              dyn_push0(stack, &spv, stack_cap, r);
              break;
            }
            case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e: {
              int32_t a = dyn_pop_i32(stack, &spv);
              int32_t take = 0;
              switch (op) {
                case 0x99: take = a == 0; break; case 0x9a: take = a != 0; break;
                case 0x9b: take = a < 0; break; case 0x9c: take = a >= 0; break;
                case 0x9d: take = a > 0; break; case 0x9e: take = a <= 0; break;
              }
              if (take) ip = in->target - 1;
              break;
            }
            case 0x9f: case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: {
              int32_t b = dyn_pop_i32(stack, &spv), a = dyn_pop_i32(stack, &spv);
              int32_t take = 0;
              switch (op) {
                case 0x9f: take = a == b; break; case 0xa0: take = a != b; break;
                case 0xa1: take = a < b; break; case 0xa2: take = a >= b; break;
                case 0xa3: take = a > b; break; case 0xa4: take = a <= b; break;
              }
              if (take) ip = in->target - 1;
              break;
            }
            case 0xa5: case 0xa6: {
              int64_t b = dyn_pop0(stack, &spv), a = dyn_pop0(stack, &spv);
              int32_t take = (op == 0xa5) ? (a == b) : (a != b);
              if (take) ip = in->target - 1;
              break;
            }
            case 0xa7: case 0xc8:
              ip = in->target - 1; break;
            case 0xaa: {
              int32_t key = dyn_pop_i32(stack, &spv);
              if (key >= in->sw_lo && key < in->sw_lo + in->sw_count)
                ip = in->sw_targets[key - in->sw_lo] - 1;
              else
                ip = in->sw_def - 1;
              break;
            }
            case 0xab: {
              int32_t key = dyn_pop_i32(stack, &spv);
              int32_t dest = in->sw_def;
              for (int32_t i = 0; i < in->sw_count; i++) {
                if (in->sw_keys[i] == key) { dest = in->sw_targets[i]; break; }
                if (in->sw_keys[i] > key) break;
              }
              ip = dest - 1;
              break;
            }
            case 0xac: case 0xad: case 0xae: case 0xaf: case 0xb0: {
              if (op == 0xad || op == 0xaf) retval = dyn_pop_cat2(stack, &spv);
              else retval = dyn_pop0(stack, &spv);
              done = 1;
              break;
            }
            case 0xb1: retval = 0; done = 1; break;
            case 0xb2: case 0xb3: case 0xb4: case 0xb5: {
              dyn_tier_resolve_field(p, in);
              DynFieldCache *fc = &in->field;
              int32_t special = __atomic_load_n(&fc->special, __ATOMIC_RELAXED);
              if (special != 0) {
                if (special == 1) dyn_push0(stack, &spv, stack_cap, jc_system_out());
                else if (special == 2) dyn_push0(stack, &spv, stack_cap, jc_system_err());
                else dyn_push0(stack, &spv, stack_cap, jc_system_in());
                break;
              }
              int32_t put = (op == 0xb3 || op == 0xb5);
              int64_t val = 0;
              int64_t base = 0;
              if (put) {
                val = dyn_pop0(stack, &spv);
                val = norm_desc(fc->fd0, val);
              }
              if (op == 0xb4 || op == 0xb5) base = dyn_pop0(stack, &spv);
              if ((op == 0xb4 || op == 0xb5) && base == 0)
                dyn_throw("java/lang/NullPointerException", "null field access");
              int32_t is_static = __atomic_load_n(&fc->is_static, __ATOMIC_RELAXED);
              if (is_static) {
                int64_t addr = __atomic_load_n(&fc->addr, __ATOMIC_RELAXED);
                jc_class *fcls = __atomic_load_n(&fc->decl, __ATOMIC_RELAXED);
                int is_ref = fc->fd0 == 'L' || fc->fd0 == '[';
                if (put) {
                  if (is_ref) jc_static_put_in_ref(fcls, (void *)(intptr_t)addr, val);
                  else jc_static_put_in(fcls, (void *)(intptr_t)addr, val);
                } else {
                  if (is_ref) val = jc_static_get_in_ref(fcls, (void *)(intptr_t)addr);
                  else val = jc_static_get_in(fcls, (void *)(intptr_t)addr);
                  val = norm_desc(fc->fd0, val);
                  dyn_push0(stack, &spv, stack_cap, val);
                  if (fc->fd0 == 'J' || fc->fd0 == 'D') dyn_push0(stack, &spv, stack_cap, 0);
                }
              } else {
                int32_t off = __atomic_load_n(&fc->offset, __ATOMIC_RELAXED);
                char *fp = (char *)(intptr_t)base + off;
                if (put) {
                  *(int64_t *)fp = val;
                } else {
                  val = *(int64_t *)fp;
                  val = norm_desc(fc->fd0, val);
                  dyn_push0(stack, &spv, stack_cap, val);
                  if (fc->fd0 == 'J' || fc->fd0 == 'D') dyn_push0(stack, &spv, stack_cap, 0);
                }
              }
              break;
            }
            case 0xb6: case 0xb7: case 0xb8: case 0xb9: {
              int32_t mnp = in->call.param_count;
              char rk = in->call.ret_kind;
              int64_t callargs[DYN_MAX_ARGS];
              int64_t jargs[64];
              for (int32_t i = mnp - 1; i >= 0; i--) {
                char k = in->call.param_kinds[i];
                if (k == 'J' || k == 'D') jargs[i] = dyn_pop_cat2(stack, &spv);
                else jargs[i] = dyn_pop0(stack, &spv);
              }
              int32_t ca = 0;
              if (op != 0xb8) {
                if (ca >= DYN_MAX_ARGS) dyn_throw("java/lang/UnsupportedOperationException", "too many arguments for dynamic call");
                callargs[ca++] = dyn_pop0(stack, &spv);
              }
              for (int32_t i = 0; i < mnp; i++) {
                if (ca >= DYN_MAX_ARGS) dyn_throw("java/lang/UnsupportedOperationException", "too many arguments for dynamic call");
                callargs[ca++] = jargs[i];
              }
              int32_t found = 0;
              int64_t r = 0;
              int32_t specialized = 0;
              if ((op == 0xb6 || op == 0xb9) && in->call.spec_cls != NULL &&
                  ca > 0 && callargs[0] != 0 &&
                  jc_class_of(callargs[0]) == in->call.spec_cls) {
                if (in->call.spec_dm != NULL) {
                  r = dyn_exec_method(in->call.spec_dm, callargs, ca);
                  specialized = 1;
                } else if (in->call.spec_fn != NULL) {
                  r = dyn_call_compiled(in->call.spec_fn, callargs, ca, rk != 'V');
                  specialized = 1;
                }
                if (specialized) {
                  __atomic_add_fetch(&in->call.spec_hits, 1, __ATOMIC_RELAXED);
                  __atomic_add_fetch(&g_tier_specialized, 1, __ATOMIC_RELAXED);
                }
              } else if ((op == 0xb6 || op == 0xb9) && in->call.spec_cls != NULL) {
                __atomic_add_fetch(&in->call.spec_misses, 1, __ATOMIC_RELAXED);
              }
              if (!specialized) {
                if ((op == 0xb6 || op == 0xb9) && ca > 0 && callargs[0] != 0 &&
                    m->site_prof != NULL) {
                  dyn_site_record(&m->site_prof[in->pc], jc_class_of(callargs[0]));
                }
                r = dyn_invoke(curinfo, op, in->cp_idx, callargs, ca, &found);
                if (!found) dyn_throw("java/lang/NoSuchMethodError", in->call.name);
              }
              dyn_push_ret(stack, &spv, stack_cap, rk, r);
              break;
            }
            case 0xba: { /* invokedynamic */
              uint16_t idx = in->cp_idx;
              if (idx == 0 || idx >= curinfo->cp_count || curinfo->cp[idx].tag != 18)
                dyn_format_error("Bad invokedynamic index");
              DynCp *e = &curinfo->cp[idx];
              uint16_t bsm_idx = e->a;
              const char *iname, *idesc;
              name_and_type(curinfo, e->b, &iname, &idesc);
              if (bsm_idx >= curinfo->bsm_count) dyn_format_error("Bad bootstrap index");
              DynBsm *bsm = &curinfo->bsms[bsm_idx];
              if (bsm->handle == 0 || bsm->handle >= curinfo->cp_count ||
                  curinfo->cp[bsm->handle].tag != 15)
                dyn_format_error("Bad bootstrap handle");
              DynCp *mh = &curinfo->cp[bsm->handle];
              const char *bo, *bn, *bd;
              cp_member(curinfo, mh->b, &bo, &bn, &bd);
              char ik[64];
              int32_t inp = 0;
              char irk = dyn_desc_params(idesc, ik, 64, &inp);
              int64_t jargs[64];
              for (int32_t i = inp - 1; i >= 0; i--) {
                if (ik[i] == 'J' || ik[i] == 'D') jargs[i] = dyn_pop_cat2(stack, &spv);
                else jargs[i] = dyn_pop0(stack, &spv);
              }
              if (strcmp(bo, "java/lang/invoke/LambdaMetafactory") == 0) {
                DynLambdaSite *site = (DynLambdaSite *)(intptr_t)e->cache;
                if (site == NULL) {
                  site = dyn_make_lambda_site(curinfo, iname, idesc, bsm);
                  e->cache = (int64_t)(intptr_t)site;
                }
                jc_object *lo = (jc_object *)jc_alloc(site->cls);
                if (lo == NULL) dyn_throw("java/lang/OutOfMemoryError", "Java heap space");
                memset((char *)lo + 8, 0, 8);
                DynLambdaInstance *inst = (DynLambdaInstance *)GC_MALLOC(sizeof(DynLambdaInstance));
                memset(inst, 0, sizeof *inst);
                inst->site = site;
                for (int32_t i = 0; i < site->cap_count && i < inp; i++) inst->captures[i] = jargs[i];
                *(DynLambdaInstance **)((char *)lo + 8) = inst;
                dyn_push_ret(stack, &spv, stack_cap, irk, (int64_t)(intptr_t)lo);
              } else if (strcmp(bo, "java/lang/invoke/StringConcatFactory") == 0) {
                int64_t sb = jc_sb_new();
                if (strcmp(bn, "makeConcatWithConstants") == 0 && bsm->argc > 0) {
                  uint16_t ridx = bsm->args[0];
                  const char *recipe = "";
                  if (ridx != 0 && ridx < curinfo->cp_count) {
                    DynCp *re = &curinfo->cp[ridx];
                    if (re->tag == 8) recipe = cp_utf8(curinfo, re->a);
                    else if (re->tag == 1) recipe = re->utf8;
                  }
                  int32_t ai = 0;
                  for (const char *rp = recipe; rp != NULL && *rp != 0;) {
                    unsigned char c = (unsigned char)*rp++;
                    if (c == 0x01 || c == 0x02) {
                      if (ai < inp) {
                        char k = ik[ai];
                        int64_t v = jargs[ai];
                        if (k == 'L') jc_sb_append_obj(sb, v);
                        else if (k == 'I' || k == 'S' || k == 'B' || k == 'Z') jc_sb_append_int(sb, (int32_t)v);
                        else if (k == 'C') jc_sb_append_char(sb, (int32_t)v);
                        else if (k == 'J') jc_sb_append_long(sb, v);
                        else if (k == 'F') jc_sb_append_float(sb, v);
                        else if (k == 'D') jc_sb_append_double(sb, v);
                        ai++;
                      }
                    } else {
                      uint32_t cp2 = c;
                      if (c >= 0xF0) {
                        cp2 = (uint32_t)(c & 0x07) << 18;
                        cp2 |= (uint32_t)((unsigned char)*rp++ & 0x3F) << 12;
                        cp2 |= (uint32_t)((unsigned char)*rp++ & 0x3F) << 6;
                        cp2 |= (uint32_t)((unsigned char)*rp++ & 0x3F);
                      } else if (c >= 0xE0) {
                        cp2 = (uint32_t)(c & 0x0F) << 12;
                        cp2 |= (uint32_t)((unsigned char)*rp++ & 0x3F) << 6;
                        cp2 |= (uint32_t)((unsigned char)*rp++ & 0x3F);
                      } else if (c >= 0xC0) {
                        cp2 = (uint32_t)(c & 0x1F) << 6;
                        cp2 |= (uint32_t)((unsigned char)*rp++ & 0x3F);
                      }
                      if (cp2 >= 0x10000) {
                        cp2 -= 0x10000;
                        jc_sb_append_char(sb, (int32_t)(0xD800 + (cp2 >> 10)));
                        jc_sb_append_char(sb, (int32_t)(0xDC00 + (cp2 & 0x3FF)));
                      } else {
                        jc_sb_append_char(sb, (int32_t)cp2);
                      }
                    }
                  }
                } else {
                  for (int32_t i = 0; i < inp; i++) {
                    char k = ik[i];
                    int64_t v = jargs[i];
                    if (k == 'L') jc_sb_append_obj(sb, v);
                    else if (k == 'I' || k == 'S' || k == 'B' || k == 'Z') jc_sb_append_int(sb, (int32_t)v);
                    else if (k == 'C') jc_sb_append_char(sb, (int32_t)v);
                    else if (k == 'J') jc_sb_append_long(sb, v);
                    else if (k == 'F') jc_sb_append_float(sb, v);
                    else if (k == 'D') jc_sb_append_double(sb, v);
                  }
                }
                int64_t res = jc_sb_to_string(sb);
                dyn_push_ret(stack, &spv, stack_cap, irk, res);
              } else {
                int64_t res = dyn_invoke_custom_indy(curinfo, idx, iname, idesc, jargs, inp);
                dyn_push_ret(stack, &spv, stack_cap, irk, res);
              }
              break;
            }
            case 0xbb: { /* new */
              jc_class *ck = dyn_tier_resolve_class(p, in, cp_class_name(curinfo, in->cp_idx));
              jc_ensure_class(ck);
              jc_object *o = (jc_object *)jc_alloc(ck);
              if (o == NULL) dyn_throw("java/lang/OutOfMemoryError", "Java heap space");
              memset((char *)o + 8, 0, (size_t)(ck->size > 8 ? ck->size - 8 : 8));
              dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)o);
              break;
            }
            case 0xbc: { /* newarray */
              uint8_t atype = (uint8_t)in->a;
              const char *adesc = "[I";
              int32_t esz = 4;
              switch (atype) {
                case 4: adesc = "[Z"; esz = 1; break;
                case 5: adesc = "[C"; esz = 2; break;
                case 6: adesc = "[F"; esz = 4; break;
                case 7: adesc = "[D"; esz = 8; break;
                case 8: adesc = "[B"; esz = 1; break;
                case 9: adesc = "[S"; esz = 2; break;
                case 10: adesc = "[I"; esz = 4; break;
                case 11: adesc = "[J"; esz = 8; break;
              }
              int32_t len = dyn_pop_i32(stack, &spv);
              jc_class *ak = dyn_get_array_class(curinfo != NULL ? curinfo->loader : 0, adesc);
              jc_array *a = (jc_array *)jc_newarray(ak, len, esz);
              dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)a);
              break;
            }
            case 0xbd: { /* anewarray */
              const char *cn = cp_class_name(curinfo, in->cp_idx);
              char adesc[512];
              if (cn[0] == '[') snprintf(adesc, sizeof adesc, "[%s", cn);
              else snprintf(adesc, sizeof adesc, "[L%s;", cn);
              jc_class *ak = dyn_get_array_class(curinfo != NULL ? curinfo->loader : 0, adesc);
              int32_t len = dyn_pop_i32(stack, &spv);
              jc_array *a = (jc_array *)jc_newarray(ak, len, 8);
              dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)a);
              break;
            }
            case 0xbe: {
              int64_t arr = dyn_pop0(stack, &spv);
              if (arr == 0) dyn_throw("java/lang/NullPointerException", "array length");
              dyn_push0(stack, &spv, stack_cap, ((jc_array *)(intptr_t)arr)->length);
              break;
            }
            case 0xbf: {
              int64_t exc = dyn_pop0(stack, &spv);
              if (exc == 0) dyn_throw("java/lang/NullPointerException", "throw null");
              jc_throw(exc);
              break;
            }
            case 0xc0: {
              jc_class *ck = dyn_tier_resolve_class(p, in, cp_class_name(curinfo, in->cp_idx));
              int64_t v = dyn_pop0(stack, &spv);
              v = jc_checkcast(v, ck);
              dyn_push0(stack, &spv, stack_cap, v);
              break;
            }
            case 0xc1: {
              jc_class *ck = dyn_tier_resolve_class(p, in, cp_class_name(curinfo, in->cp_idx));
              int64_t v = dyn_pop0(stack, &spv);
              dyn_push0(stack, &spv, stack_cap, jc_instanceof(v, ck) ? 1 : 0);
              break;
            }
            case 0xc2: { int64_t o = dyn_pop0(stack, &spv); jc_monitor_enter(o); break; }
            case 0xc3: { int64_t o = dyn_pop0(stack, &spv); jc_monitor_exit(o); break; }
            case 0xc5: {
              jc_class *ak = dyn_tier_resolve_class(p, in, cp_class_name(curinfo, in->cp_idx));
              int32_t dims = in->b;
              int32_t lens[32];
              for (int32_t i = dims - 1; i >= 0; i--) lens[i] = dyn_pop_i32(stack, &spv);
              void *a = jc_multianewarray(ak, dims, lens);
              dyn_push0(stack, &spv, stack_cap, (int64_t)(intptr_t)a);
              break;
            }
            case 0xc6: case 0xc7: {
              int64_t v = dyn_pop0(stack, &spv);
              int32_t take = (op == 0xc6) ? (v == 0) : (v != 0);
              if (take) ip = in->target - 1;
              break;
            }
            default: {
              char msg[128];
              snprintf(msg, sizeof msg, "unsupported bytecode opcode 0x%02x", (unsigned)op);
              dyn_throw("java/lang/UnsupportedOperationException", msg);
            }
          }
          dyn_bounds(stack, spv, stack_cap);
          sp = spv;
          ip++;
        }
        jc_frame_pop();
        jc_method_leave(prev_loader);
#ifdef JC_DEBUG
        if (jc_jvmti_active())
          jc_jvmti_method_exit(m->cls, m->name, m->desc, retval);
#endif
        return retval;
      }
    }
    /* Exception thrown in this method: frame was already detached by jc_throw. */
    free(f);
    int64_t exc = jc_take_pending();
    int32_t handler = -1;
    int32_t lpc = last_pc;
    for (int32_t i = 0; i < m->exc_count; i++) {
      DynExc *e = &m->excs[i];
      if (lpc < (int32_t)e->start || lpc >= (int32_t)e->end) continue;
      if (e->catch_idx != 0) {
        JcDynClass *curinfo = m->owner_info;
        const char *cn = cp_class_name(curinfo, e->catch_idx);
        jc_class *ck = dyn_resolve_class_name(curinfo, cn);
        if (!jc_instanceof(exc, ck)) continue;
      }
      handler = e->handler;
      break;
    }
    if (handler < 0) {
      jc_method_leave(prev_loader);
      jc_throw(exc);
    }
    sp = 0;
    stack[sp++] = exc;
    pc = handler;
    if (prog != NULL) {
      int32_t hip = prog->pc_to_ip[handler];
      if (hip >= 0) ip = hip;
      else prog = NULL;
    }
  }
}

static int64_t dyn_lambda_invoke(DynLambdaSite *site, int64_t receiver,
                                 const int64_t *in_args, int32_t in_argc);


static int64_t dyn_invoke_no_cp(jc_class *cur_cls, int32_t opcode,
                                const char *owner, const char *name, const char *desc,
                                int64_t *args, int32_t argc, int32_t *found_out) {
  *found_out = 0;
  char kinds[64];
  int32_t np = 0;
  char retk = dyn_desc_params(desc, kinds, 64, &np);
  int32_t is_static = (opcode == 0xb8);
  int32_t is_special = (opcode == 0xb7);
  int32_t is_iface = (opcode == 0xb9);
  int32_t is_virtual = (opcode == 0xb6 || is_iface);
  JcDynClass *curinfo = dyn_info_for(cur_cls);
  jc_class *owner_cls = dyn_resolve_class_name(curinfo, owner);
  if (strcmp(name, "<init>") == 0) is_special = 1;
  if (is_static) {
    jc_ensure_class(owner_cls);
    JcDynMethod *dm = NULL;
    if (dyn_find_dynamic_method(owner_cls, name, desc, 1, &dm) ||
        dyn_find_dynamic_method(owner_cls, name, desc, -1, &dm)) {
      if (dm->code == NULL) dyn_throw("java/lang/AbstractMethodError", name);
      *found_out = 1;
      return dyn_exec_method(dm, args, argc);
    }
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(owner_cls, name, desc, 1, 0, &info) && info.fn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
    int32_t found = 0;
    int64_t r = dyn_builtin_call(owner, name, desc, 0, args, argc, cur_cls, &found);
    if (found) { *found_out = 1; return r; }
  } else if (is_special) {
    JcDynMethod *dm = NULL;
    if (dyn_find_declared_dynamic_method(owner_cls, name, desc, &dm)) {
      *found_out = 1;
      return dyn_exec_method(dm, args, argc);
    }
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(owner_cls, name, desc, 1, 1, &info) && info.fn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
    int32_t found = 0;
    int64_t r = dyn_builtin_call(owner, name, desc, 0, args, argc, cur_cls, &found);
    if (found) { *found_out = 1; return r; }
  } else {
    if (argc < 1 || args[0] == 0) dyn_throw("java/lang/NullPointerException", "null lambda receiver");
    jc_class *recv_cls = jc_class_of(args[0]);
    JcDynMethod *dm = NULL;
    if (recv_cls != NULL && dyn_find_dynamic_method(recv_cls, name, desc, 0, &dm)) {
      if (dm->code == NULL) dyn_throw("java/lang/AbstractMethodError", name);
      *found_out = 1;
      return dyn_exec_method(dm, args, argc);
    }
    if (recv_cls != NULL) {
      jc_reflect_method_info info;
      if (jc_reflect_lookup_method(recv_cls, name, desc, 1, 0, &info) && info.fn != NULL) {
        *found_out = 1;
        return dyn_call_compiled(info.fn, args, argc, retk != 'V');
      }
    }
    int32_t found = 0;
    int64_t r = dyn_builtin_call(owner, name, desc, is_virtual ? 1 : 0, args, argc, cur_cls, &found);
    if (found) { *found_out = 1; return r; }
    if (recv_cls != NULL && owner_cls != NULL) {
      void *ifn = jc_itab_lookup_opt(recv_cls, owner_cls, name, desc);
      if (ifn != NULL) {
        *found_out = 1;
        return dyn_call_compiled(ifn, args, argc, retk != 'V');
      }
    }
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(owner_cls, name, desc, 1, 0, &info) && info.fn != NULL) {
      *found_out = 1;
      return dyn_call_compiled(info.fn, args, argc, retk != 'V');
    }
  }
  char msg[512];
  snprintf(msg, sizeof msg, "%s.%s%s", owner, name, desc);
  dyn_throw("java/lang/NoSuchMethodError", msg);
  return 0;
}

static int64_t dyn_lambda_invoke(DynLambdaSite *site, int64_t receiver,
                                 const int64_t *in_args, int32_t in_argc) {
  if (receiver == 0) dyn_throw("java/lang/NullPointerException", "null lambda");
  DynLambdaInstance *inst = *(DynLambdaInstance **)((char *)(intptr_t)receiver + 8);
  if (inst == NULL || inst->site == NULL) dyn_throw("java/lang/NullPointerException", "lambda state");
  int64_t callargs[DYN_MAX_ARGS];
  int32_t ca = 0;
  int32_t is_ctor = (site->impl_kind == 8);
  int64_t new_obj = 0;
  if (is_ctor) {
    jc_ensure_class(site->impl_owner);
    jc_object *o = (jc_object *)jc_alloc(site->impl_owner);
    if (o == NULL) dyn_throw("java/lang/OutOfMemoryError", "Java heap space");
    memset((char *)o + 8, 0, (size_t)(site->impl_owner->size > 8 ? site->impl_owner->size - 8 : 8));
    new_obj = (int64_t)(intptr_t)o;
    callargs[ca++] = new_obj;
  }
  for (int32_t i = 0; i < site->cap_count && ca < DYN_MAX_ARGS; i++)
    callargs[ca++] = inst->captures[i];
  for (int32_t i = 0; i < in_argc && ca < DYN_MAX_ARGS; i++)
    callargs[ca++] = in_args[i];
  int32_t op = 0xb6;
  if (site->impl_kind == 6) op = 0xb8;
  else if (site->impl_kind == 7 || site->impl_kind == 8) op = 0xb7;
  else if (site->impl_kind == 9) op = 0xb9;
  int32_t found = 0;
  const char *iname = site->impl_kind == 8 ? "<init>" : site->impl_name;
  int64_t r = dyn_invoke_no_cp(site->cls, op, site->impl_owner->name, iname,
                                site->impl_desc, callargs, ca, &found);
  if (!found) dyn_throw("java/lang/NoSuchMethodError", iname);
  if (is_ctor) return new_obj;
  return r;
}

static DynLambdaSite *dyn_make_lambda_site(JcDynClass *cur, const char *iname,
                                           const char *idesc, DynBsm *bsm) {
  /* Bootstrap arguments: samMethodType, implMethod, instantiatedMethodType. */
  if (bsm->argc < 3) dyn_throw("java/lang/UnsupportedOperationException", "malformed LambdaMetafactory bootstrap");
  DynCp *sam = &cur->cp[bsm->args[0]];
  DynCp *impl = &cur->cp[bsm->args[1]];
  if (sam->tag != 16 || impl->tag != 15) dyn_throw("java/lang/UnsupportedOperationException", "unsupported LambdaMetafactory arguments");
  const char *sam_desc = cp_utf8(cur, sam->a);
  const char *io, *in, *id;
  cp_member(cur, impl->b, &io, &in, &id);
  int32_t iret = (idesc != NULL && idesc[0] == '(');
  (void)iret;
  /* Functional interface is the indy return type. */
  const char *idp = strchr(idesc, ')');
  if (idp == NULL || idp[1] != 'L') dyn_throw("java/lang/UnsupportedOperationException", "unsupported lambda call site");
  char iface_name[512];
  const char *semi = strchr(idp + 2, ';');
  if (semi == NULL) dyn_throw("java/lang/UnsupportedOperationException", "unsupported lambda call site");
  size_t n = (size_t)(semi - (idp + 2));
  if (n >= sizeof iface_name) n = sizeof iface_name - 1;
  memcpy(iface_name, idp + 2, n);
  iface_name[n] = '\0';
  jc_class *iface = dyn_resolve_class_name(cur, iface_name);
  jc_class *iowner = dyn_resolve_class_name(cur, io);
  DynLambdaSite *site = (DynLambdaSite *)GC_MALLOC(sizeof(DynLambdaSite));
  memset(site, 0, sizeof *site);
  site->impl_kind = impl->mhkind;
  site->impl_owner = iowner;
  site->impl_name = in;
  site->impl_desc = id;
  char ik[64];
  int32_t inp = 0;
  site->ret_kind = dyn_desc_params(id, ik, 64, &inp);
  site->has_ret = site->ret_kind != 'V';
  /* Factory arguments become captured values. */
  char fk[64];
  int32_t fn = 0;
  dyn_desc_params(idesc, fk, 64, &fn);
  if (fn > DYN_MAX_ARGS) fn = DYN_MAX_ARGS;
  site->cap_count = fn;
  for (int32_t i = 0; i < fn; i++) site->cap_kinds[i] = fk[i];

  /* Build the synthetic lambda class implementing the functional interface. */
  char cname[128];
  int32_t seq = __atomic_add_fetch(&g_lambda_class_seq, 1, __ATOMIC_RELAXED);
  snprintf(cname, sizeof cname, "jc/DynLambda$%d", seq);
  JcDynClass *info = (JcDynClass *)GC_MALLOC(sizeof(JcDynClass));
  memset(info, 0, sizeof *info);
  jc_class *k = (jc_class *)GC_MALLOC(sizeof(jc_class));
  memset(k, 0, sizeof *k);
  jc_class_ptr_register(k);
  k->name = dyn_strdup(cname);
  k->super = jc_class_for_name("java/lang/Object");
  k->kind = 0;
  k->size = 16;
  k->access_flags = 0x0001 | 0x1000; /* public synthetic */
  k->class_hash = (uint64_t)fnv_hash((const uint8_t *)cname, (int32_t)strlen(cname));
  info->cls = k;
  info->loader = cur != NULL ? cur->loader : 0;
  info->r_class.cls = k;
  info->methods = (JcDynMethod *)GC_MALLOC(sizeof(JcDynMethod));
  memset(info->methods, 0, sizeof(JcDynMethod));
  JcDynMethod *m = &info->methods[0];
  m->cls = k;
  m->name = iname;
  m->desc = sam_desc;
  m->access = 0x0001; /* public instance */
  m->arg_count = desc_abi_args(sam_desc, 0, &m->param_slots);
  m->lambda_site = site;
  if (g_next_slot >= JC_MAX_TRAMPOLINES)
    dyn_throw("java/lang/UnsupportedOperationException", "dynamic method table exhausted");
  m->slot = g_next_slot++;
  m->trampoline = jc_dyn_trampoline_at(m->slot);
  dyn_slot_table()[m->slot] = m;
  m->owner_info = info;
  info->method_count = 1;
  site->cls = k;
  site->method = m;
  /* Vtable slot 0 defaults to inherited Object behavior. */
  k->vtable_len = 1;
  k->vtable = (void **)GC_MALLOC(sizeof(void *));
  k->vtable[0] = NULL;
  info->v_names = (const char **)GC_MALLOC(sizeof(const char *));
  info->v_descs = (const char **)GC_MALLOC(sizeof(const char *));
  info->v_names[0] = "toString";
  info->v_descs[0] = "()Ljava/lang/String;";
  info->v_count = 1;
  jc_class *ifaces[1] = {iface};
  k->interfaces = (const jc_class *const *)GC_MALLOC(sizeof(jc_class *));
  ((jc_class **)k->interfaces)[0] = iface;
  k->interfaces_count = 1;
  jc_iface_method *im = (jc_iface_method *)GC_MALLOC(sizeof(jc_iface_method));
  im->name = iname;
  im->desc = sam_desc;
  im->fn = m->trampoline;
  jc_iface_map *maps = (jc_iface_map *)GC_MALLOC(sizeof(jc_iface_map));
  maps[0].iface = iface;
  maps[0].count = 1;
  maps[0].methods = im;
  k->ifaces = maps;
  k->iface_count = 1;
  /* Reflection metadata for the SAM method. */
  info->r_methods = (jc_reflect_method *)GC_MALLOC(sizeof(jc_reflect_method));
  info->r_methods[0].name = iname;
  info->r_methods[0].desc = sam_desc;
  info->r_methods[0].fn = m->trampoline;
  info->r_methods[0].access = m->access;
  info->r_methods[0].pcount = m->arg_count;
  info->r_method_count = 1;
  info->r_class.methods = info->r_methods;
  info->r_class.mcount = 1;
  info->published = 1;
  int64_t lambda_loader = cur != NULL ? cur->loader : 0;
  if (lambda_loader == 0 || dyn_loader_is_global(lambda_loader)) {
    jc_class_meta *lm = jc_class_meta_for(k, 1);
    if (lm != NULL) lm->dyn_info = info;
    pthread_mutex_lock(&g_dyn_mu);
    info->next = g_dyn;
    g_dyn = info;
    pthread_mutex_unlock(&g_dyn_mu);
  } else {
    jc_class_register_runtime(k, lambda_loader);
    if (k->meta != NULL) k->meta->dyn_info = info;
  }
  (void)ifaces;
  return site;
}

/* Trampoline target shared with runtime/jc_dyn_trampolines.c. */
int64_t jc_dyn_trampoline_dispatch(int32_t slot, int64_t a0, int64_t a1, int64_t a2,
                                   int64_t a3, int64_t a4, int64_t a5, int64_t a6,
                                   int64_t a7) {
  JcDynMethod **table = dyn_slot_table();
  if (slot < 0 || slot >= JC_MAX_TRAMPOLINES || table[slot] == NULL) {
    dyn_throw("java/lang/InternalError", "invalid dynamic method trampoline");
    return 0;
  }
  int64_t args[8] = {a0, a1, a2, a3, a4, a5, a6, a7};
  JcDynMethod *m = table[slot];
  if (m->lambda_site != NULL) {
    return dyn_lambda_invoke((DynLambdaSite *)m->lambda_site, a0, args + 1, m->arg_count - 1);
  }
  return dyn_exec_method(m, args, m->arg_count);
}

int64_t jc_mh_lookup_define_class(int64_t lookup, int64_t bytes) {
  if (lookup == 0 || bytes == 0) jc_throw_null();
  JcDynBuiltinCall dummy;
  (void)dummy;
  /* Access state lives at offset 8 of a Lookup object (see jc_invoke.c). */
  void *lk = *(void **)((char *)(intptr_t)lookup + 8);
  if (lk == NULL) jc_throw_null();
  jc_class *lookup_cls = *(jc_class **)lk;
  int32_t modes = *(int32_t *)((char *)lk + 16);
  if ((modes & 0x02) == 0) {
    dyn_throw("java/lang/IllegalAccessException", "lookup does not have private access");
  }
  if ((modes & 0x10) == 0) {
    dyn_throw("java/lang/IllegalAccessException", "lookup does not have module access");
  }
  if (lookup_cls == NULL) jc_throw_null();
  int64_t loader = jc_class_get_classloader((int64_t)(intptr_t)lookup_cls);
  jc_array *arr = (jc_array *)(intptr_t)bytes;
  if (arr->length <= 0) dyn_format_error("Empty class file");
  uint8_t *raw = (uint8_t *)GC_MALLOC((size_t)arr->length);
  memcpy(raw, arr->data, (size_t)arr->length);
  JcDynClass *preview = parse_class_bytes(raw, arr->length);
  uint16_t this_class = (uint16_t)preview->cp[0].i32;
  const char *actual = cp_class_name(preview, this_class);
  if (!dyn_same_package(lookup_cls->name, actual)) {
    char msg[768];
    snprintf(msg, sizeof msg, "%s not in same package as lookup class", actual);
    dyn_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  jc_class *k = jc_dynamic_define_from_bytes(loader, 0, bytes, 0, arr->length);
  if (k == NULL) return 0;
  jc_classloader_record_dynamic(loader, k);
  return (int64_t)(intptr_t)k;
}


static int64_t dyn_lookup_state_ptr(int64_t lookup) {
  if (lookup == 0) jc_throw_null();
  void *lk = *(void **)((char *)(intptr_t)lookup + 8);
  if (lk == NULL) jc_throw_null();
  return (int64_t)(intptr_t)lk;
}

static int32_t dyn_lookup_options(int64_t options, int32_t *nestmate, int32_t *strong) {
  *nestmate = 0;
  *strong = 0;
  if (options == 0) return 1;
  jc_array *a = (jc_array *)(intptr_t)options;
  if (a->klass == NULL || strcmp(a->klass->name, "[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;") != 0)
    dyn_throw("java/lang/IllegalArgumentException", "bad ClassOption array");
  for (int32_t i = 0; i < a->length; i++) {
    int64_t item = *(int64_t *)(a->data + (size_t)i * 8);
    if (item == 0) jc_throw_null();
    int32_t ord = jc_enum_ordinal(item);
    if (ord == 0) *nestmate = 1;
    else if (ord == 1) *strong = 1;
    else dyn_throw("java/lang/IllegalArgumentException", "bad ClassOption");
  }
  return 1;
}

static int64_t dyn_define_hidden_common(int64_t lookup, int64_t bytes, int64_t class_data,
                                        int32_t initialize, int64_t options) {
  if (lookup == 0 || bytes == 0) jc_throw_null();
  int64_t lkp = dyn_lookup_state_ptr(lookup);
  jc_class *lookup_cls = *(jc_class **)(intptr_t)lkp;
  int32_t modes = *(int32_t *)((char *)(intptr_t)lkp + 16);
  if ((modes & 0x02) == 0)
    dyn_throw("java/lang/IllegalAccessException", "lookup does not have private access");
  if (lookup_cls == NULL) jc_throw_null();
  int32_t nestmate = 0, strong = 0;
  dyn_lookup_options(options, &nestmate, &strong);
  jc_array *arr = (jc_array *)(intptr_t)bytes;
  if (arr->length <= 0) dyn_format_error("Empty class file");
  uint8_t *raw = (uint8_t *)GC_MALLOC((size_t)arr->length);
  memcpy(raw, arr->data, (size_t)arr->length);
  JcDynClass *preview = parse_class_bytes(raw, arr->length);
  uint16_t this_class = (uint16_t)preview->cp[0].i32;
  const char *actual = cp_class_name(preview, this_class);
  if (!dyn_same_package(lookup_cls->name, actual)) {
    char msg[768];
    snprintf(msg, sizeof msg, "%s not in same package as lookup class", actual);
    dyn_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  int64_t loader = jc_class_get_classloader((int64_t)(intptr_t)lookup_cls);
  jc_class *k = dyn_define_from_bytes_opts(loader, 0, bytes, 0, arr->length, 1,
                                           nestmate, strong, class_data, lookup_cls);
  if (k == NULL) return 0;
  if (initialize) jc_ensure_class(k);
  return jc_mh_lookup_for_class(k);
}

int64_t jc_mh_lookup_define_hidden_class(int64_t lookup, int64_t bytes, int32_t initialize, int64_t options) {
  return dyn_define_hidden_common(lookup, bytes, 0, initialize, options);
}

int64_t jc_mh_lookup_define_hidden_class_with_data(int64_t lookup, int64_t bytes, int64_t class_data,
                                                   int32_t initialize, int64_t options) {
  return dyn_define_hidden_common(lookup, bytes, class_data, initialize, options);
}

static const char *const g_class_option_names[2] = {"NESTMATE", "STRONG"};
static int64_t g_class_option_cache[2];

int64_t jc_lookup_class_option(int32_t ordinal) {
  if (ordinal < 0 || ordinal >= 2)
    dyn_throw("java/lang/IllegalArgumentException", "bad ClassOption ordinal");
  if (g_class_option_cache[ordinal] != 0) return g_class_option_cache[ordinal];
  jc_class *k = jc_class_for_name("java/lang/invoke/MethodHandles$Lookup$ClassOption");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o, dyn_str(g_class_option_names[ordinal]), ordinal);
  g_class_option_cache[ordinal] = (int64_t)(intptr_t)o;
  return g_class_option_cache[ordinal];
}

int64_t jc_lookup_class_option_values(void) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, 2, 8);
  for (int32_t i = 0; i < 2; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = jc_lookup_class_option(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_lookup_class_option_valueOf(int64_t name) {
  if (name == 0) jc_throw_null();
  char *want = (char *)GC_MALLOC((size_t)((jc_string *)(intptr_t)name)->length * 3 + 1);
  jc_string *str = (jc_string *)(intptr_t)name;
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) want[n++] = (char)c;
    else if (c < 0x800) { want[n++] = (char)(0xC0 | (c >> 6)); want[n++] = (char)(0x80 | (c & 0x3F)); }
    else { want[n++] = (char)(0xE0 | (c >> 12)); want[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); want[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  want[n] = '\0';
  for (int32_t i = 0; i < 2; i++)
    if (strcmp(want, g_class_option_names[i]) == 0) return jc_lookup_class_option(i);
  char msg[128];
  snprintf(msg, sizeof msg, "No enum constant %s", want);
  dyn_throw("java/lang/IllegalArgumentException", msg);
  return 0;
}

static void *dyn_iface_default_in(jc_class *iface, const char *name,
                                  const char *desc, int32_t depth) {
  if (iface == NULL || depth > 64) return NULL;
  JcDynClass *info = dyn_info_for(iface);
  if (info != NULL) {
    for (int32_t i = 0; i < info->method_count; i++) {
      JcDynMethod *m = &info->methods[i];
      if ((m->access & (0x0008 | 0x0002 | 0x0400)) != 0) continue;
      if (m->trampoline != NULL && strcmp(m->name, name) == 0 &&
          strcmp(m->desc, desc) == 0) return m->trampoline;
    }
  }
  jc_reflect_method_info rinfo;
  if (jc_reflect_lookup_method(iface, name, desc, 0, 0, &rinfo) &&
      rinfo.fn != NULL && (rinfo.access & (0x0400 | 0x0008 | 0x0002)) == 0) {
    return rinfo.fn;
  }
  if (iface->interfaces != NULL) {
    for (int32_t i = 0; i < iface->interfaces_count; i++) {
      void *fn = dyn_iface_default_in((jc_class *)iface->interfaces[i], name, desc, depth + 1);
      if (fn != NULL) return fn;
    }
  }
  return NULL;
}

void *jc_dynamic_default_method(jc_class *k, jc_class *iface,
                                const char *name, const char *desc) {
  if (name == NULL || desc == NULL) return NULL;
  if (iface != NULL) {
    void *fn = dyn_iface_default_in(iface, name, desc, 0);
    if (fn != NULL) return fn;
  }
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->interfaces == NULL) continue;
    for (int32_t i = 0; i < c->interfaces_count; i++) {
      void *fn = dyn_iface_default_in((jc_class *)c->interfaces[i], name, desc, 0);
      if (fn != NULL) return fn;
    }
  }
  return NULL;
}

static void dyn_clear_info_slots(JcDynClass *d) {
  if (d == NULL || d->methods == NULL) return;
  JcDynMethod **table = dyn_slot_table();
  for (int32_t i = 0; i < d->method_count; i++) {
    int32_t slot = d->methods[i].slot;
    if (slot >= 0 && slot < JC_MAX_TRAMPOLINES && table[slot] == &d->methods[i])
      table[slot] = NULL;
  }
}

void jc_dynamic_release_meta(jc_class_meta *meta) {
  if (meta == NULL) return;
  JcDynClass *d = (JcDynClass *)meta->dyn_info;
  if (d == NULL) return;
  pthread_mutex_lock(&g_dyn_mu);
  dyn_clear_info_slots(d);
  dyn_global_untrack_locked(d);
  dyn_profile_untrack_locked(d);
  meta->dyn_info = NULL;
  pthread_mutex_unlock(&g_dyn_mu);
}

void jc_dynamic_unregister_loader(int64_t loader) {
  pthread_mutex_lock(&g_dyn_mu);
  for (int32_t i = g_dyn_profile_count - 1; i >= 0; i--) {
    JcDynClass *d = (JcDynClass *)g_dyn_profile_classes[i];
    if (d == NULL || d->loader != loader) continue;
    dyn_clear_info_slots(d);
    dyn_global_untrack_locked(d);
    g_dyn_profile_classes[i] = g_dyn_profile_classes[--g_dyn_profile_count];
  }
  JcDynClass **pp = &g_dyn;
  while (*pp != NULL) {
    JcDynClass *d = *pp;
    if (d->loader == loader) {
      *pp = d->next;
      dyn_clear_info_slots(d);
      d->next = NULL;
      continue;
    }
    pp = &d->next;
  }
  pthread_mutex_unlock(&g_dyn_mu);
}


int64_t jc_aot_invoke_redefined(jc_class *cls, const char *name, const char *desc,
                                const int64_t *args, int32_t argc, int32_t *handled) {
  if (handled != NULL) *handled = 0;
  if (cls == NULL || name == NULL || desc == NULL) return 0;
  JcDynClass *info = dyn_info_for(cls);
  if (info == NULL || !info->aot_overlay) return 0;
  for (int32_t i = 0; i < info->method_count; i++) {
    JcDynMethod *m = &info->methods[i];
    if (m->name == NULL || m->desc == NULL) continue;
    if (strcmp(m->name, name) != 0 || strcmp(m->desc, desc) != 0) continue;
    if (m->code == NULL || (m->access & (0x0100 | 0x0400)) != 0) return 0;
    if (handled != NULL) *handled = 1;
    return dyn_exec_method(m, args, argc);
  }
  return 0;
}
