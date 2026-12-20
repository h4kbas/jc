/* JPMS module descriptors, module layers, Module/ModuleLayer reflection and
 * module-aware service discovery for the closed-world runtime. */
#include "jc.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct jc_mod_req {
  const char *module;
  int32_t flags;
  int32_t _pad;
  const char *version;
} jc_mod_req;

typedef struct jc_mod_export {
  const char *package;
  int32_t flags;
  int32_t target_count;
  const char **targets;
} jc_mod_export;

typedef struct jc_mod_provide {
  const char *service;
  int32_t provider_count;
  int32_t _pad;
  const char **providers;
} jc_mod_provide;

typedef struct jc_module_meta {
  const char *name;
  const char *version;
  const char *main_class;
  int32_t flags;
  int32_t automatic;
  int32_t jdk;
  int32_t boot;
  int32_t index;
  int32_t require_count;
  int32_t export_count;
  int32_t open_count;
  int32_t use_count;
  int32_t provide_count;
  int32_t package_count;
  int32_t read_count;
  char **reads;
  int32_t *read_indices;
  jc_mod_req *requires;
  jc_mod_export *exports;
  jc_mod_export *opens;
  const char **uses;
  jc_mod_provide *provides;
  const char **packages;
  const char *location;
} jc_module_meta;

typedef struct jc_member_ref {
  int32_t meta;
  int32_t idx;
} jc_member_ref;

typedef struct jc_mref_state {
  int32_t meta;
  int32_t _pad;
  int64_t obj;
} jc_mref_state;

typedef struct jc_config_state {
  int32_t id;
  int32_t module_count;
  int32_t *modules;
  int64_t parents_obj;
  int64_t obj;
  int64_t *rm_objs;
} jc_config_state;

typedef struct jc_rm_state {
  int64_t config_obj;
  int32_t meta;
  int32_t _pad;
  int64_t obj;
  int64_t ref_obj;
  int64_t reads_obj;
} jc_rm_state;

typedef struct jc_layer_state {
  int32_t id;
  int32_t module_count;
  int32_t *modules;
  int64_t obj;
  int64_t config_obj;
  int64_t parents_obj;
  int64_t loader_obj;
  int64_t *module_objs;
  int64_t *module_loaders;
  int64_t controller_obj;
  struct jc_layer_state *next;
} jc_layer_state;

typedef struct jc_finder_state {
  int32_t id;
  int32_t count;
  int32_t *mods;
  int64_t obj;
} jc_finder_state;

static jc_module_meta *g_modules;
static int32_t g_module_count;
static const jc_class_module *g_bindings;
static int32_t g_binding_count;

typedef struct jc_pkg_binding {
  const char *pkg;
  int64_t module_obj;
  struct jc_pkg_binding *next;
} jc_pkg_binding;

static jc_layer_state *g_layers;
static int32_t g_next_layer_id = 1;
static int64_t g_boot_layer;
static int64_t g_empty_layer;
static int64_t g_empty_config;
static int64_t *g_boot_module_objs;
static int64_t g_enum_modifier[4];
static int64_t g_enum_req_modifier[4];
static int64_t g_enum_exp_modifier[2];
static int64_t g_enum_open_modifier[2];
static int32_t g_next_config_id = 1;

/* --------------------------------------------------------------- helpers */

static char *jm_utf8(int64_t s) {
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

static int64_t jm_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *jm_strdup(const char *s, size_t n) {
  char *out = (char *)GC_MALLOC(n + 1);
  if (n > 0) memcpy(out, s, n);
  out[n] = '\0';
  return out;
}

static char *jm_dup(const char *s) {
  if (s == NULL) return NULL;
  return jm_strdup(s, strlen(s));
}

static int32_t jm_str_eq(const char *a, const char *b) {
  return a != NULL && b != NULL && strcmp(a, b) == 0;
}

static int32_t jm_ends_with(const char *s, const char *suf) {
  if (s == NULL || suf == NULL) return 0;
  size_t ns = strlen(s), nf = strlen(suf);
  return ns >= nf && strcmp(s + ns - nf, suf) == 0;
}

static char *jm_dotted_to_internal(const char *s) {
  if (s == NULL) return NULL;
  char *out = jm_dup(s);
  for (char *p = out; *p; p++) if (*p == '.') *p = '/';
  return out;
}

static const char *jm_internal_to_dotted(const char *s) {
  if (s == NULL) return NULL;
  char *out = jm_dup(s);
  for (char *p = out; *p; p++) if (*p == '/') *p = '.';
  return out;
}

static jc_module_meta *jm_meta(int32_t idx) {
  if (idx < 0 || idx >= g_module_count) return NULL;
  return &g_modules[idx];
}

static int32_t jm_find_meta(const char *name) {
  if (name == NULL) return -1;
  for (int32_t i = 0; i < g_module_count; i++) {
    if (jm_str_eq(g_modules[i].name, name)) return i;
  }
  return -1;
}

static int64_t jm_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg != NULL ? msg : "");
  return 0;
}

static int64_t jm_list_new(void) {
  jc_class *k = jc_class_for_name("java/util/ArrayList");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_list_init(o);
  return o;
}

static int64_t jm_set_new(void) {
  jc_class *k = jc_class_for_name("java/util/HashSet");
  if (k == NULL) k = jc_class_for_name("java/util/Set");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_hashset_init(o);
  return o;
}

static void jm_set_add_str(int64_t set, const char *s) {
  jc_set_add(set, jm_str(s));
}

static int64_t jm_map_new(void) {
  jc_class *k = jc_class_for_name("java/util/HashMap");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_map_init(o);
  return o;
}

static int64_t jm_obj_new(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void jm_sb_append_cstr(int64_t sb, const char *s) {
  if (s == NULL) s = "";
  jc_sb_append_str(sb, jm_str(s));
}

static const char *jm_flags_tostring(uint16_t flags, int32_t kind, char *buf, size_t cap) {
  buf[0] = '\0';
  const char *names[4] = {"", "", "", ""};
  if (kind == 0) {
    names[0] = "open"; names[1] = "automatic"; names[2] = "synthetic"; names[3] = "mandated";
  } else if (kind == 1) {
    names[0] = "transitive"; names[1] = "static"; names[2] = "synthetic"; names[3] = "mandated";
  } else {
    names[0] = "synthetic"; names[1] = "mandated";
  }
  size_t n = 0;
  if (kind == 0) {
    int order[4] = {0x20, 0x1000, 0x8000, 0};
    (void)order;
    if (flags & 0x20) { n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[0]); }
    if (flags & 0x1000) { n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[2]); }
    if (flags & 0x8000) { n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[3]); }
  } else if (kind == 1) {
    if (flags & 0x20) n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[0]);
    if (flags & 0x40) n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[1]);
    if (flags & 0x1000) n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[2]);
    if (flags & 0x8000) n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[3]);
  } else {
    if (flags & 0x1000) n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[0]);
    if (flags & 0x8000) n += (size_t)snprintf(buf + n, cap - n, "%s%s", n ? " " : "", names[1]);
  }
  return buf;
}

/* ------------------------------------------------------ metadata parsing */

static int32_t jm_count_fields(char *line) {
  int32_t n = 1;
  for (char *p = line; *p; p++) if (*p == '\t') n++;
  return n;
}

static int32_t jm_split_tabs(char *line, char **fields, int32_t max) {
  int32_t n = 0;
  if (max <= 0) return 0;
  fields[n++] = line;
  for (char *p = line; *p; p++) {
    if (*p == '\t') {
      *p = '\0';
      if (n < max) fields[n++] = p + 1;
    }
  }
  return n;
}

static char **jm_split_commas(const char *s, int32_t *count) {
  *count = 0;
  if (s == NULL || s[0] == '\0') return NULL;
  int32_t n = 1;
  for (const char *p = s; *p; p++) if (*p == ',') n++;
  char **out = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  const char *start = s;
  int32_t k = 0;
  for (const char *p = s;; p++) {
    if (*p == ',' || *p == '\0') {
      out[k++] = jm_strdup(start, (size_t)(p - start));
      if (*p == '\0') break;
      start = p + 1;
    }
  }
  *count = k;
  return out;
}

void jc_register_modules(const char *const *meta, int32_t count,
                         const jc_class_module *bindings, int32_t binding_count) {
  g_bindings = bindings;
  g_binding_count = binding_count;
  g_module_count = count > 0 ? count : 0;
  g_modules = g_module_count > 0 ? (jc_module_meta *)GC_MALLOC(sizeof(jc_module_meta) * (size_t)g_module_count) : NULL;
  if (g_modules != NULL) memset(g_modules, 0, sizeof(jc_module_meta) * (size_t)g_module_count);
  for (int32_t i = 0; i < g_module_count; i++) {
    jc_module_meta *m = &g_modules[i];
    m->index = i;
    const char *raw = meta != NULL ? meta[i] : NULL;
    if (raw == NULL) continue;
    char *buf = jm_dup(raw);
    /* Count lines. */
    int32_t line_count = 0;
    for (char *p = buf; *p; p++) if (*p == '\n') line_count++;
    if (buf[0] != '\0') line_count++;
    char **lines = (char **)GC_MALLOC(sizeof(char *) * (size_t)(line_count > 0 ? line_count : 1));
    int32_t ln = 0;
    char *start = buf;
    for (char *p = buf;; p++) {
      if (*p == '\n' || *p == '\0') {
        char end = *p;
        *p = '\0';
        if (p > start || end == '\n') {
          if (p > start) lines[ln++] = start;
        }
        if (end == '\0') break;
        start = p + 1;
      }
    }
    /* Count record kinds first. */
    int32_t nr = 0, ne = 0, no = 0, nu = 0, np = 0, nk = 0, nd = 0;
    for (int32_t j = 0; j < ln; j++) {
      switch (lines[j][0]) {
      case 'R': nr++; break;
      case 'E': ne++; break;
      case 'O': no++; break;
      case 'U': nu++; break;
      case 'P': np++; break;
      case 'K': nk++; break;
      case 'D': nd++; break;
      default: break;
      }
    }
    m->require_count = nr;
    m->export_count = ne;
    m->open_count = no;
    m->use_count = nu;
    m->provide_count = np;
    m->package_count = nk;
    m->read_count = nd;
    if (nr) m->requires = (jc_mod_req *)GC_MALLOC(sizeof(jc_mod_req) * (size_t)nr);
    if (ne) m->exports = (jc_mod_export *)GC_MALLOC(sizeof(jc_mod_export) * (size_t)ne);
    if (no) m->opens = (jc_mod_export *)GC_MALLOC(sizeof(jc_mod_export) * (size_t)no);
    if (nu) m->uses = (const char **)GC_MALLOC(sizeof(char *) * (size_t)nu);
    if (np) m->provides = (jc_mod_provide *)GC_MALLOC(sizeof(jc_mod_provide) * (size_t)np);
    if (nk) m->packages = (const char **)GC_MALLOC(sizeof(char *) * (size_t)nk);
    if (nd) m->reads = (char **)GC_MALLOC(sizeof(char *) * (size_t)nd);
    int32_t ir = 0, ie = 0, io = 0, iu = 0, ip = 0, ik = 0, id = 0;
    for (int32_t j = 0; j < ln; j++) {
      char *f[12];
      int32_t nf = jm_split_tabs(lines[j], f, 12);
      if (nf < 2) continue;
      switch (f[0][0]) {
      case 'M':
        if (nf >= 7) {
          m->name = f[1];
          m->version = f[2][0] ? f[2] : NULL;
          m->flags = atoi(f[3]);
          m->automatic = atoi(f[4]);
          m->main_class = f[5][0] ? f[5] : NULL;
          m->jdk = atoi(f[6]);
          m->boot = nf >= 8 ? atoi(f[7]) : 1;
        }
        break;
      case 'R':
        if (ir < nr && nf >= 4) {
          m->requires[ir].module = f[1];
          m->requires[ir].flags = atoi(f[2]);
          m->requires[ir].version = f[3][0] ? f[3] : NULL;
          ir++;
        }
        break;
      case 'E':
        if (ie < ne && nf >= 4) {
          m->exports[ie].package = f[1];
          m->exports[ie].flags = atoi(f[2]);
          m->exports[ie].targets = (const char **)jm_split_commas(f[3], &m->exports[ie].target_count);
          ie++;
        }
        break;
      case 'O':
        if (io < no && nf >= 4) {
          m->opens[io].package = f[1];
          m->opens[io].flags = atoi(f[2]);
          m->opens[io].targets = (const char **)jm_split_commas(f[3], &m->opens[io].target_count);
          io++;
        }
        break;
      case 'U':
        if (iu < nu) m->uses[iu++] = f[1];
        break;
      case 'P':
        if (ip < np && nf >= 3) {
          m->provides[ip].service = f[1];
          m->provides[ip].providers = (const char **)jm_split_commas(f[2], &m->provides[ip].provider_count);
          ip++;
        }
        break;
      case 'K':
        if (ik < nk) m->packages[ik++] = f[1];
        break;
      case 'D':
        if (id < nd) m->reads[id++] = f[1];
        break;
      default:
        break;
      }
    }
  }
  /* Resolve readability target names to indices now that all modules parsed. */
  for (int32_t i = 0; i < g_module_count; i++) {
    jc_module_meta *m = &g_modules[i];
    if (m->read_count <= 0) continue;
    m->read_indices = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)m->read_count);
    for (int32_t j = 0; j < m->read_count; j++) {
      m->read_indices[j] = jm_find_meta(m->reads[j]);
    }
  }
}

/* -------------------------------------------------------- module objects */

static int32_t jm_obj_meta(int64_t o) {
  if (o == 0) { jc_throw_null(); return -1; }
  return *(int32_t *)((char *)(intptr_t)o + 8);
}

static int32_t jm_obj_layer_id(int64_t o) {
  if (o == 0) { jc_throw_null(); return -1; }
  return *(int32_t *)((char *)(intptr_t)o + 12);
}

static jc_layer_state *jm_find_layer(int32_t id) {
  for (jc_layer_state *l = g_layers; l != NULL; l = l->next) {
    if (l->id == id) return l;
  }
  return NULL;
}

static int64_t jm_module_obj_for_layer(int32_t meta_idx, jc_layer_state *layer) {
  int64_t o = jm_obj_new("java/lang/Module");
  if (o == 0) return 0;
  *(int32_t *)((char *)(intptr_t)o + 8) = meta_idx;
  *(int32_t *)((char *)(intptr_t)o + 12) = layer != NULL ? layer->id : -1;
  return o;
}

static int64_t jm_boot_module_obj(int32_t idx) {
  if (idx < 0 || idx >= g_module_count) return 0;
  if (jm_find_layer(0) == NULL) jc_layer_boot();
  if (g_boot_module_objs == NULL) {
    g_boot_module_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(g_module_count > 0 ? g_module_count : 1));
  }
  if (g_boot_module_objs[idx] == 0) {
    g_boot_module_objs[idx] = jm_module_obj_for_layer(idx, jm_find_layer(0));
  }
  return g_boot_module_objs[idx];
}

static int64_t jm_unnamed_module_obj(int64_t loader) {
  jc_loader_state *st = jc_classloader_state_for(loader, 1);
  int64_t existing = (int64_t)(intptr_t)jc_loader_aux_get(st, JC_LOADER_AUX_UNNAMED_MODULE);
  if (existing != 0) return existing;
  int64_t mod = jm_obj_new("java/lang/Module");
  if (mod != 0) {
    *(int32_t *)((char *)(intptr_t)mod + 8) = -1;
    *(int32_t *)((char *)(intptr_t)mod + 12) = -1;
    jc_loader_aux_set(st, JC_LOADER_AUX_UNNAMED_MODULE, (void *)(intptr_t)mod);
  }
  return mod;
}

static int64_t jm_layer_obj_for(jc_layer_state *st) {
  if (st == NULL) return 0;
  if (st->obj != 0) return st->obj;
  st->obj = jm_obj_new("java/lang/ModuleLayer");
  if (st->obj != 0) *(jc_layer_state **)((char *)(intptr_t)st->obj + 8) = st;
  return st->obj;
}

static jc_layer_state *jm_layer_of(int64_t o) {
  if (o == 0) { jc_throw_null(); return NULL; }
  jc_layer_state *st = *(jc_layer_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static int64_t jm_descriptor_obj(int32_t meta_idx) {
  int64_t o = jm_obj_new("java/lang/module/ModuleDescriptor");
  if (o == 0) return 0;
  *(int64_t *)((char *)(intptr_t)o + 8) = meta_idx;
  return o;
}

static int32_t jm_descriptor_meta(int64_t o) {
  if (o == 0) { jc_throw_null(); return -1; }
  return (int32_t)*(int64_t *)((char *)(intptr_t)o + 8);
}

static int64_t jm_member_obj(const char *cls, int32_t meta, int32_t idx) {
  int64_t o = jm_obj_new(cls);
  if (o == 0) return 0;
  jc_member_ref *r = (jc_member_ref *)GC_MALLOC(sizeof(jc_member_ref));
  r->meta = meta;
  r->idx = idx;
  *(jc_member_ref **)((char *)(intptr_t)o + 8) = r;
  return o;
}

static jc_member_ref *jm_member_of(int64_t o) {
  if (o == 0) { jc_throw_null(); return NULL; }
  jc_member_ref *r = *(jc_member_ref **)((char *)(intptr_t)o + 8);
  if (r == NULL) jc_throw_null();
  return r;
}

/* --------------------------------------------------------- collections */

static int64_t jm_optional(int64_t v) {
  return v != 0 ? jc_optional_of(v) : jc_optional_empty();
}

static int64_t jm_version_obj(const char *version) {
  if (version == NULL || version[0] == '\0') return 0;
  int64_t o = jm_obj_new("java/lang/module/ModuleDescriptor$Version");
  if (o == 0) return 0;
  *(const char **)((char *)(intptr_t)o + 8) = jm_dup(version);
  return o;
}

static int64_t jm_layer_list(jc_layer_state *parent) {
  int64_t list = jm_list_new();
  if (parent != NULL && parent->id >= 0) {
    jc_list_add(list, jm_layer_obj_for(parent));
  }
  return list;
}

/* --------------------------------------------------------- Module API */

static int64_t jm_pkg_module_for(int64_t loader, const char *pkg);

int64_t jc_class_getModule(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY && k->component != NULL) {
    return jc_class_getModule((int64_t)(intptr_t)k->component);
  }
  int64_t loader = jc_class_get_classloader(cls);
  if (k->name != NULL) {
    const char *slash = strrchr(k->name, '/');
    if (slash != NULL) {
      size_t n = (size_t)(slash - k->name);
      char *pkg = (char *)GC_MALLOC(n + 1);
      for (size_t i = 0; i < n; i++) pkg[i] = k->name[i] == '/' ? '.' : k->name[i];
      pkg[n] = '\0';
      int64_t bound = jm_pkg_module_for(loader, pkg);
      if (bound != 0) return bound;
    }
  }
  for (int32_t i = 0; i < g_binding_count; i++) {
    if ((const jc_class *)k == g_bindings[i].klass) {
      int32_t idx = g_bindings[i].module_index;
      if (idx >= 0 && idx < g_module_count) return jm_boot_module_obj(idx);
      return jm_unnamed_module_obj(loader);
    }
  }
  /* Fall back to JDK package ownership or unnamed. */
  if (k->name != NULL) {
    const char *n = k->name;
    if (strncmp(n, "java/", 5) == 0 || strncmp(n, "jdk/", 4) == 0 ||
        strncmp(n, "sun/", 4) == 0 || strncmp(n, "com/sun/", 8) == 0 ||
        strncmp(n, "javax/", 6) == 0) {
      int32_t idx = jm_find_meta("java.base");
      if (idx >= 0) return jm_boot_module_obj(idx);
    }
  }
  return jm_unnamed_module_obj(loader);
}

int32_t jc_module_isNamed(int64_t o) { return jm_obj_meta(o) >= 0; }

int64_t jc_module_getName(int64_t o) {
  int32_t idx = jm_obj_meta(o);
  jc_module_meta *m = jm_meta(idx);
  return m != NULL ? jm_str(m->name) : 0;
}

int64_t jc_module_getClassLoader(int64_t o) {
  int32_t idx = jm_obj_meta(o);
  if (idx < 0) {
    return jc_classloader_getSystem();
  }
  jc_module_meta *m = jm_meta(idx);
  if (m == NULL) return 0;
  if (m->jdk) return 0;
  int32_t lid = jm_obj_layer_id(o);
  jc_layer_state *layer = jm_find_layer(lid);
  if (layer != NULL) {
    if (layer->module_loaders != NULL) {
      for (int32_t i = 0; i < layer->module_count; i++) {
        if (layer->modules[i] == idx && layer->module_loaders[i] != 0)
          return layer->module_loaders[i];
      }
    }
    if (layer->loader_obj != 0) return layer->loader_obj;
  }
  return jc_classloader_getSystem();
}

int64_t jc_module_getDescriptor(int64_t o) {
  int32_t idx = jm_obj_meta(o);
  if (idx < 0) return 0;
  return jm_descriptor_obj(idx);
}

static int64_t jm_empty_config_obj(void);

int64_t jc_module_getLayer(int64_t o) {
  int32_t idx = jm_obj_meta(o);
  if (idx < 0) return 0;
  int32_t lid = jm_obj_layer_id(o);
  jc_layer_state *layer = jm_find_layer(lid);
  if (layer == NULL) return 0;
  return jm_layer_obj_for(layer);
}

static int32_t jm_meta_reads(int32_t from, int32_t to) {
  if (from < 0 || to < 0) return 0;
  if (from == to) return 1;
  jc_module_meta *m = jm_meta(from);
  if (m == NULL) return 0;
  if (m->automatic) return 1;
  for (int32_t i = 0; i < m->read_count; i++) {
    if (m->read_indices[i] == to) return 1;
  }
  return 0;
}

int32_t jc_module_canRead(int64_t a, int64_t b) {
  if (b == 0) { jc_throw_null(); return 0; }
  int32_t ma = jm_obj_meta(a), mb = jm_obj_meta(b);
  if (mb < 0) return ma < 0; /* named modules do not read unnamed */
  if (ma < 0) return 1;      /* unnamed reads all modules */
  return jm_meta_reads(ma, mb);
}

int32_t jc_module_canUse(int64_t m, int64_t cls) {
  if (cls == 0) { jc_throw_null(); return 0; }
  int32_t idx = jm_obj_meta(m);
  if (idx < 0) return 1;
  jc_module_meta *meta = jm_meta(idx);
  if (meta == NULL || cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->name == NULL) return 0;
  const char *dotted = jm_internal_to_dotted(k->name);
  if (meta->automatic) return 1;
  for (int32_t i = 0; i < meta->use_count; i++) {
    if (jm_str_eq(meta->uses[i], dotted)) return 1;
  }
  return 0;
}

static int32_t jm_find_export(jc_module_meta *m, const char *pkg, int32_t *targeted) {
  *targeted = 0;
  if (m == NULL || pkg == NULL) return 0;
  for (int32_t i = 0; i < m->export_count; i++) {
    if (jm_str_eq(m->exports[i].package, pkg)) {
      *targeted = m->exports[i].target_count > 0;
      return 1;
    }
  }
  return 0;
}

static int32_t jm_export_allows(jc_module_meta *m, const char *pkg, int32_t other_meta) {
  if (m == NULL) return 0;
  if (m->automatic) return 1;
  for (int32_t i = 0; i < m->export_count; i++) {
    if (!jm_str_eq(m->exports[i].package, pkg)) continue;
    if (m->exports[i].target_count == 0) return 1;
    if (other_meta < 0) {
      for (int32_t j = 0; j < m->exports[i].target_count; j++) {
        if (jm_str_eq(m->exports[i].targets[j], "ALL-UNNAMED")) return 1;
      }
      return 0;
    }
    jc_module_meta *om = jm_meta(other_meta);
    if (om == NULL) return 0;
    for (int32_t j = 0; j < m->exports[i].target_count; j++) {
      if (jm_str_eq(m->exports[i].targets[j], om->name)) return 1;
    }
    return 0;
  }
  return 0;
}

static int32_t jm_open_allows(jc_module_meta *m, const char *pkg, int32_t other_meta) {
  if (m == NULL) return 0;
  if (m->automatic || (m->flags & 0x20)) return 1;
  for (int32_t i = 0; i < m->open_count; i++) {
    if (!jm_str_eq(m->opens[i].package, pkg)) continue;
    if (m->opens[i].target_count == 0) return 1;
    if (other_meta < 0) {
      for (int32_t j = 0; j < m->opens[i].target_count; j++) {
        if (jm_str_eq(m->opens[i].targets[j], "ALL-UNNAMED")) return 1;
      }
      return 0;
    }
    jc_module_meta *om = jm_meta(other_meta);
    if (om == NULL) return 0;
    for (int32_t j = 0; j < m->opens[i].target_count; j++) {
      if (jm_str_eq(m->opens[i].targets[j], om->name)) return 1;
    }
    return 0;
  }
  return 0;
}

int32_t jc_module_isExported1(int64_t m, int64_t pkg) {
  if (pkg == 0) { jc_throw_null(); return 0; }
  int32_t idx = jm_obj_meta(m);
  if (idx < 0) return 1;
  jc_module_meta *meta = jm_meta(idx);
  char *p = jm_utf8(pkg);
  if (meta != NULL && meta->automatic) { return 1; }
  int32_t targeted = 0;
  int32_t found = jm_find_export(meta, p, &targeted);
  return found && !targeted;
}

int32_t jc_module_isExported2(int64_t m, int64_t pkg, int64_t other) {
  if (pkg == 0 || other == 0) { jc_throw_null(); return 0; }
  int32_t idx = jm_obj_meta(m);
  if (idx < 0) return 1;
  int32_t oidx = jm_obj_meta(other);
  if (oidx < 0) {
    /* Export to unknown/unnamed module: unqualified exports only (and all for automatic). */
    jc_module_meta *meta = jm_meta(idx);
    if (meta != NULL && meta->automatic) return 1;
    char *p = jm_utf8(pkg);
    return jm_export_allows(meta, p, -1);
  }
  char *p = jm_utf8(pkg);
  return jm_export_allows(jm_meta(idx), p, oidx);
}

int32_t jc_module_isOpen1(int64_t m, int64_t pkg) {
  if (pkg == 0) { jc_throw_null(); return 0; }
  int32_t idx = jm_obj_meta(m);
  if (idx < 0) return 1;
  jc_module_meta *meta = jm_meta(idx);
  if (meta != NULL && (meta->automatic || (meta->flags & 0x20))) return 1;
  char *p = jm_utf8(pkg);
  if (meta == NULL) return 0;
  for (int32_t i = 0; i < meta->open_count; i++) {
    if (jm_str_eq(meta->opens[i].package, p) && meta->opens[i].target_count == 0) return 1;
  }
  return 0;
}

int32_t jc_module_isOpen2(int64_t m, int64_t pkg, int64_t other) {
  if (pkg == 0 || other == 0) { jc_throw_null(); return 0; }
  int32_t idx = jm_obj_meta(m);
  if (idx < 0) return 1;
  int32_t oidx = jm_obj_meta(other);
  char *p = jm_utf8(pkg);
  return jm_open_allows(jm_meta(idx), p, oidx);
}

static int32_t jm_package_of_class(const char *name, char *buf, size_t cap) {
  if (name == NULL || name[0] == '\0') return 0;
  const char *slash = strrchr(name, '/');
  if (slash == NULL) return 0;
  size_t n = (size_t)(slash - name);
  if (n >= cap) n = cap - 1;
  memcpy(buf, name, n);
  buf[n] = '\0';
  for (size_t i = 0; i < n; i++) if (buf[i] == '/') buf[i] = '.';
  return 1;
}

int64_t jc_module_getPackages(int64_t o) {
  int32_t idx = jm_obj_meta(o);
  int64_t set = jm_set_new();
  if (idx < 0) {
    /* Unnamed module packages are the packages of unbound compiled classes. */
    for (int32_t i = 0; i < g_binding_count; i++) {
      if (g_bindings[i].module_index >= 0) continue;
      const jc_class *k = g_bindings[i].klass;
      char buf[512];
      if (k != NULL && jm_package_of_class(k->name, buf, sizeof buf)) jm_set_add_str(set, buf);
    }
    return set;
  }
  jc_module_meta *m = jm_meta(idx);
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->package_count; i++) jm_set_add_str(set, m->packages[i]);
  return set;
}

int64_t jc_module_getResourceAsStream(int64_t m, int64_t name) {
  (void)m;
  if (name == 0) jc_throw_null();
  char *n = jm_utf8(name);
  int64_t loader = jc_classloader_getSystem();
  return jc_classloader_v_getResourceAsStream(loader, name);
}

int64_t jc_module_toString(int64_t o) {
  int32_t idx = jm_obj_meta(o);
  if (idx < 0) {
    char buf[64];
    snprintf(buf, sizeof buf, "unnamed module @%x", (unsigned)((uintptr_t)o >> 4));
    return jm_str(buf);
  }
  jc_module_meta *m = jm_meta(idx);
  if (m == NULL) return jm_str("module ?");
  int64_t sb = jc_sb_new();
  jm_sb_append_cstr(sb, "module ");
  jm_sb_append_cstr(sb, m->name);
  if (m->version != NULL) {
    jm_sb_append_cstr(sb, "@");
    jm_sb_append_cstr(sb, m->version);
  }
  return jc_sb_to_string(sb);
}

int32_t jc_module_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jm_obj_meta(a) == jm_obj_meta(b) && jm_obj_layer_id(a) == jm_obj_layer_id(b);
}

int32_t jc_module_hashCode(int64_t m) {
  int32_t idx = jm_obj_meta(m);
  return idx * 31 + jm_obj_layer_id(m);
}

int64_t jc_module_addReads(int64_t m, int64_t other) {
  if (other == 0) jc_throw_null();
  int32_t mi = jm_obj_meta(m), oi = jm_obj_meta(other);
  if (mi >= 0 && oi >= 0) {
    jc_module_meta *meta = jm_meta(mi);
    if (meta != NULL && !jm_meta_reads(mi, oi)) {
      if (meta->read_indices == NULL && meta->read_count == 0) {
        meta->read_indices = (int32_t *)GC_MALLOC(sizeof(int32_t));
      } else {
        int32_t *ni = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(meta->read_count + 1));
        memcpy(ni, meta->read_indices, sizeof(int32_t) * (size_t)meta->read_count);
        meta->read_indices = ni;
      }
      meta->read_indices[meta->read_count++] = oi;
    }
  }
  return m;
}

static int64_t jm_module_add_open(int32_t open, int64_t m, int64_t pkg, int64_t other) {
  int32_t mi = jm_obj_meta(m);
  if (mi < 0) return m;
  if (pkg == 0 || other == 0) jc_throw_null();
  jc_module_meta *meta = jm_meta(mi);
  if (meta == NULL) return m;
  char *p = jm_utf8(pkg);
  int32_t oi = jm_obj_meta(other);
  const char *target = NULL;
  if (oi >= 0) {
    jc_module_meta *om = jm_meta(oi);
    target = om != NULL ? om->name : NULL;
  }
  jc_mod_export *arr = open ? meta->opens : meta->exports;
  int32_t count = open ? meta->open_count : meta->export_count;
  for (int32_t i = 0; i < count; i++) {
    if (!jm_str_eq(arr[i].package, p)) continue;
    if (arr[i].target_count == 0) return m;
    if (target != NULL) {
      for (int32_t j = 0; j < arr[i].target_count; j++)
        if (jm_str_eq(arr[i].targets[j], target)) return m;
    }
    const char **nt = (const char **)GC_MALLOC(sizeof(char *) * (size_t)(arr[i].target_count + 1));
    for (int32_t j = 0; j < arr[i].target_count; j++) nt[j] = arr[i].targets[j];
    nt[arr[i].target_count] = target != NULL ? target : "ALL-UNNAMED";
    arr[i].targets = nt;
    arr[i].target_count++;
    return m;
  }
  jc_mod_export *na = (jc_mod_export *)GC_MALLOC(sizeof(jc_mod_export) * (size_t)(count + 1));
  for (int32_t i = 0; i < count; i++) na[i] = arr[i];
  na[count].package = p;
  na[count].flags = 0;
  na[count].target_count = 1;
  const char **nt = (const char **)GC_MALLOC(sizeof(char *));
  nt[0] = target != NULL ? target : "ALL-UNNAMED";
  na[count].targets = nt;
  if (open) { meta->opens = na; meta->open_count = count + 1; }
  else { meta->exports = na; meta->export_count = count + 1; }
  return m;
}

int64_t jc_module_addExports(int64_t m, int64_t pkg, int64_t other) {
  return jm_module_add_open(0, m, pkg, other);
}

int64_t jc_module_addOpens(int64_t m, int64_t pkg, int64_t other) {
  return jm_module_add_open(1, m, pkg, other);
}

int64_t jc_module_addUses(int64_t m, int64_t cls) {
  (void)cls;
  return m;
}

/* --------------------------------------------------- ModuleDescriptor API */

static jc_module_meta *jm_desc_meta(int64_t d) {
  return jm_meta(jm_descriptor_meta(d));
}

int64_t jc_md_name(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  return m != NULL ? jm_str(m->name) : jm_str("");
}

static int64_t jm_modifier_set(int32_t kind, uint16_t flags) {
  int64_t set = jm_set_new();
  int32_t ords[4];
  int32_t n = 0;
  if (kind == 0) {
    if (flags & 0x20) ords[n++] = 0;
    if (flags & 0x1000) ords[n++] = 2;
    if (flags & 0x8000) ords[n++] = 3;
  } else if (kind == 1) {
    if (flags & 0x20) ords[n++] = 0;
    if (flags & 0x40) ords[n++] = 1;
    if (flags & 0x1000) ords[n++] = 2;
    if (flags & 0x8000) ords[n++] = 3;
  } else {
    if (flags & 0x1000) ords[n++] = 0;
    if (flags & 0x8000) ords[n++] = 1;
  }
  for (int32_t i = 0; i < n; i++) jc_set_add(set, jc_module_mod_enum(kind, ords[i]));
  return set;
}

int64_t jc_md_modifiers(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  uint16_t flags = m != NULL ? (uint16_t)m->flags : 0;
  int64_t set = jm_modifier_set(0, flags);
  if (m != NULL && m->automatic) {
    /* AUTOMATIC is represented by the automatic flag rather than a classfile flag. */
    /* It is ordinal 1; insert it explicitly. */
    jc_set_add(set, jc_module_mod_enum(0, 1));
  }
  return set;
}

int32_t jc_md_isOpen(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  return m != NULL && (m->flags & 0x20) != 0;
}

int32_t jc_md_isAutomatic(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  return m != NULL && m->automatic != 0;
}

int64_t jc_md_requires(int64_t d) {
  int32_t idx = jm_descriptor_meta(d);
  jc_module_meta *m = jm_meta(idx);
  int64_t set = jm_set_new();
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->require_count; i++) {
    jc_set_add(set, jm_member_obj("java/lang/module/ModuleDescriptor$Requires", idx, i));
  }
  return set;
}

int64_t jc_md_exports(int64_t d) {
  int32_t idx = jm_descriptor_meta(d);
  jc_module_meta *m = jm_meta(idx);
  int64_t set = jm_set_new();
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->export_count; i++) {
    jc_set_add(set, jm_member_obj("java/lang/module/ModuleDescriptor$Exports", idx, i));
  }
  return set;
}

int64_t jc_md_opens(int64_t d) {
  int32_t idx = jm_descriptor_meta(d);
  jc_module_meta *m = jm_meta(idx);
  int64_t set = jm_set_new();
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->open_count; i++) {
    jc_set_add(set, jm_member_obj("java/lang/module/ModuleDescriptor$Opens", idx, i));
  }
  return set;
}

int64_t jc_md_uses(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  int64_t set = jm_set_new();
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->use_count; i++) jm_set_add_str(set, m->uses[i]);
  return set;
}

int64_t jc_md_provides(int64_t d) {
  int32_t idx = jm_descriptor_meta(d);
  jc_module_meta *m = jm_meta(idx);
  int64_t set = jm_set_new();
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->provide_count; i++) {
    jc_set_add(set, jm_member_obj("java/lang/module/ModuleDescriptor$Provides", idx, i));
  }
  return set;
}

int64_t jc_md_version(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  if (m == NULL || m->version == NULL) return jc_optional_empty();
  return jc_optional_of(jm_version_obj(m->version));
}

int64_t jc_md_rawVersion(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  if (m == NULL || m->version == NULL) return jc_optional_empty();
  return jc_optional_of(jm_str(m->version));
}

int64_t jc_md_mainClass(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  if (m == NULL || m->main_class == NULL) return jc_optional_empty();
  return jc_optional_of(jm_str(m->main_class));
}

int64_t jc_md_packages(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  int64_t set = jm_set_new();
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->package_count; i++) jm_set_add_str(set, m->packages[i]);
  return set;
}

int64_t jc_md_toNameAndVersion(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  if (m == NULL) return jm_str("");
  int64_t sb = jc_sb_new();
  jm_sb_append_cstr(sb, m->name);
  if (m->version != NULL) {
    jm_sb_append_cstr(sb, "@");
    jm_sb_append_cstr(sb, m->version);
  }
  return jc_sb_to_string(sb);
}

/* ---- nested descriptor members ---- */

int64_t jc_mdr_name(int64_t o) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL || r->idx >= m->require_count) return jm_str("");
  return jm_str(m->requires[r->idx].module);
}

int64_t jc_mdr_modifiers(int64_t o) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL || r->idx >= m->require_count) return jm_set_new();
  return jm_modifier_set(1, (uint16_t)m->requires[r->idx].flags);
}

int64_t jc_mdr_compiledVersion(int64_t o) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL || r->idx >= m->require_count || m->requires[r->idx].version == NULL) return jc_optional_empty();
  return jc_optional_of(jm_version_obj(m->requires[r->idx].version));
}

int64_t jc_mdr_rawCompiledVersion(int64_t o) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL || r->idx >= m->require_count || m->requires[r->idx].version == NULL) return jc_optional_empty();
  return jc_optional_of(jm_str(m->requires[r->idx].version));
}

static int64_t jm_export_meta_common(int64_t o, int32_t open, const char *what) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL) return 0;
  jc_mod_export *arr = open ? m->opens : m->exports;
  int32_t count = open ? m->open_count : m->export_count;
  if (r->idx < 0 || r->idx >= count) return 0;
  jc_mod_export *e = &arr[r->idx];
  if (strcmp(what, "source") == 0) return jm_str(e->package);
  if (strcmp(what, "targets") == 0) {
    int64_t set = jm_set_new();
    for (int32_t i = 0; i < e->target_count; i++) jm_set_add_str(set, e->targets[i]);
    return set;
  }
  if (strcmp(what, "qualified") == 0) return e->target_count > 0;
  if (strcmp(what, "modifiers") == 0) return jm_modifier_set(2, (uint16_t)e->flags);
  return 0;
}

int64_t jc_mde_source(int64_t o) { return jm_export_meta_common(o, 0, "source"); }
int64_t jc_mde_targets(int64_t o) { return jm_export_meta_common(o, 0, "targets"); }
int32_t jc_mde_isQualified(int64_t o) { return (int32_t)jm_export_meta_common(o, 0, "qualified"); }
int64_t jc_mde_modifiers(int64_t o) { return jm_export_meta_common(o, 0, "modifiers"); }
int64_t jc_mdo_source(int64_t o) { return jm_export_meta_common(o, 1, "source"); }
int64_t jc_mdo_targets(int64_t o) { return jm_export_meta_common(o, 1, "targets"); }
int32_t jc_mdo_isQualified(int64_t o) { return (int32_t)jm_export_meta_common(o, 1, "qualified"); }
int64_t jc_mdo_modifiers(int64_t o) { return jm_export_meta_common(o, 1, "modifiers"); }

static jc_mod_provide *jm_provide_of(int64_t o) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL || r->idx < 0 || r->idx >= m->provide_count) return NULL;
  return &m->provides[r->idx];
}

int64_t jc_mdp_service(int64_t o) {
  jc_mod_provide *p = jm_provide_of(o);
  return jm_str(p != NULL ? p->service : "");
}

int64_t jc_mdp_providers(int64_t o) {
  jc_mod_provide *p = jm_provide_of(o);
  int64_t list = jm_list_new();
  if (p != NULL) {
    for (int32_t i = 0; i < p->provider_count; i++) jc_list_add(list, jm_str(p->providers[i]));
  }
  return list;
}

/* ---- toString/equals/hashCode/compareTo for descriptor members ---- */

int64_t jc_mdr_toString(int64_t o) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL || r->idx >= m->require_count) return jm_str("");
  jc_mod_req *rq = &m->requires[r->idx];
  int64_t sb = jc_sb_new();
  char flags[128];
  jm_flags_tostring((uint16_t)rq->flags, 1, flags, sizeof flags);
  if (flags[0]) { jm_sb_append_cstr(sb, flags); jm_sb_append_cstr(sb, " "); }
  jm_sb_append_cstr(sb, rq->module);
  if (rq->version != NULL) { jm_sb_append_cstr(sb, "@"); jm_sb_append_cstr(sb, rq->version); }
  return jc_sb_to_string(sb);
}

static void jm_sb_append_to_targets(int64_t sb, const char **targets, int32_t count) {
  if (count <= 0) return;
  const char **sorted = (const char **)GC_MALLOC(sizeof(char *) * (size_t)count);
  for (int32_t i = 0; i < count; i++) {
    const char *t = targets[i] != NULL ? targets[i] : "";
    int32_t j = i;
    while (j > 0 && strcmp(sorted[j - 1], t) > 0) {
      sorted[j] = sorted[j - 1];
      j--;
    }
    sorted[j] = t;
  }
  jm_sb_append_cstr(sb, " to [");
  for (int32_t i = 0; i < count; i++) {
    if (i > 0) jm_sb_append_cstr(sb, ", ");
    jm_sb_append_cstr(sb, sorted[i]);
  }
  jm_sb_append_cstr(sb, "]");
}

static int64_t jm_export_tostring(int64_t o, int32_t open) {
  jc_member_ref *r = jm_member_of(o);
  jc_module_meta *m = jm_meta(r->meta);
  if (m == NULL) return jm_str("");
  jc_mod_export *e = open ? &m->opens[r->idx] : &m->exports[r->idx];
  int64_t sb = jc_sb_new();
  char flags[128];
  jm_flags_tostring((uint16_t)e->flags, 2, flags, sizeof flags);
  if (flags[0]) { jm_sb_append_cstr(sb, flags); jm_sb_append_cstr(sb, " "); }
  jm_sb_append_cstr(sb, e->package);
  if (e->target_count > 0) jm_sb_append_to_targets(sb, e->targets, e->target_count);
  return jc_sb_to_string(sb);
}

int64_t jc_mde_toString(int64_t o) { return jm_export_tostring(o, 0); }
int64_t jc_mdo_toString(int64_t o) { return jm_export_tostring(o, 1); }

int64_t jc_mdp_toString(int64_t o) {
  jc_mod_provide *p = jm_provide_of(o);
  if (p == NULL) return jm_str("");
  int64_t sb = jc_sb_new();
  jm_sb_append_cstr(sb, p->service);
  jm_sb_append_cstr(sb, " with [");
  for (int32_t i = 0; i < p->provider_count; i++) {
    if (i > 0) jm_sb_append_cstr(sb, ", ");
    jm_sb_append_cstr(sb, p->providers[i]);
  }
  jm_sb_append_cstr(sb, "]");
  return jc_sb_to_string(sb);
}

int32_t jc_mdr_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int64_t sa = jc_mdr_toString(a), sb = jc_mdr_toString(b);
  return jc_str_equals(sa, sb);
}
int32_t jc_mde_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_str_equals(jc_mde_toString(a), jc_mde_toString(b));
}
int32_t jc_mdo_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_str_equals(jc_mdo_toString(a), jc_mdo_toString(b));
}
int32_t jc_mdp_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_str_equals(jc_mdp_toString(a), jc_mdp_toString(b));
}
static int32_t jm_str_hash(const char *s) {
  int32_t h = 0;
  if (s == NULL) return 0;
  for (; *s; s++) h = h * 31 + (unsigned char)*s;
  return h;
}
int32_t jc_mdr_hashCode(int64_t o) { return jm_str_hash(jm_utf8(jc_mdr_toString(o))); }
int32_t jc_mde_hashCode(int64_t o) { return jm_str_hash(jm_utf8(jc_mde_toString(o))); }
int32_t jc_mdo_hashCode(int64_t o) { return jm_str_hash(jm_utf8(jc_mdo_toString(o))); }
int32_t jc_mdp_hashCode(int64_t o) { return jm_str_hash(jm_utf8(jc_mdp_toString(o))); }
int32_t jc_mdr_compareTo(int64_t a, int64_t b) { return jc_str_compareTo(jc_mdr_toString(a), jc_mdr_toString(b)); }
int32_t jc_mde_compareTo(int64_t a, int64_t b) { return jc_str_compareTo(jc_mde_toString(a), jc_mde_toString(b)); }
int32_t jc_mdo_compareTo(int64_t a, int64_t b) { return jc_str_compareTo(jc_mdo_toString(a), jc_mdo_toString(b)); }
int32_t jc_mdp_compareTo(int64_t a, int64_t b) { return jc_str_compareTo(jc_mdp_toString(a), jc_mdp_toString(b)); }

int64_t jc_md_toString(int64_t d) {
  jc_module_meta *m = jm_desc_meta(d);
  if (m == NULL) return jm_str("module ?");
  int64_t sb = jc_sb_new();
  jm_sb_append_cstr(sb, "module { name: ");
  jm_sb_append_cstr(sb, m->name);
  if (m->version != NULL) { jm_sb_append_cstr(sb, "@"); jm_sb_append_cstr(sb, m->version); }
  if (m->require_count > 0) {
    jm_sb_append_cstr(sb, ", [");
    for (int32_t i = 0; i < m->require_count; i++) {
      if (i > 0) jm_sb_append_cstr(sb, ", ");
      char flags[128];
      jm_flags_tostring((uint16_t)m->requires[i].flags, 1, flags, sizeof flags);
      if (flags[0]) { jm_sb_append_cstr(sb, flags); jm_sb_append_cstr(sb, " "); }
      jm_sb_append_cstr(sb, m->requires[i].module);
      if (m->requires[i].version != NULL) {
        jm_sb_append_cstr(sb, "@"); jm_sb_append_cstr(sb, m->requires[i].version);
      }
    }
    jm_sb_append_cstr(sb, "]");
  }
  if (m->use_count > 0) {
    jm_sb_append_cstr(sb, ", uses: [");
    for (int32_t i = 0; i < m->use_count; i++) {
      if (i > 0) jm_sb_append_cstr(sb, ", ");
      jm_sb_append_cstr(sb, m->uses[i]);
    }
    jm_sb_append_cstr(sb, "]");
  }
  if (m->export_count > 0) {
    jm_sb_append_cstr(sb, ", exports: [");
    for (int32_t i = 0; i < m->export_count; i++) {
      if (i > 0) jm_sb_append_cstr(sb, ", ");
      jm_sb_append_cstr(sb, m->exports[i].package);
      if (m->exports[i].target_count > 0)
        jm_sb_append_to_targets(sb, m->exports[i].targets, m->exports[i].target_count);
    }
    jm_sb_append_cstr(sb, "]");
  }
  if (m->open_count > 0) {
    jm_sb_append_cstr(sb, ", opens: [");
    for (int32_t i = 0; i < m->open_count; i++) {
      if (i > 0) jm_sb_append_cstr(sb, ", ");
      jm_sb_append_cstr(sb, m->opens[i].package);
      if (m->opens[i].target_count > 0)
        jm_sb_append_to_targets(sb, m->opens[i].targets, m->opens[i].target_count);
    }
    jm_sb_append_cstr(sb, "]");
  }
  if (m->provide_count > 0) {
    jm_sb_append_cstr(sb, ", provides: [");
    for (int32_t i = 0; i < m->provide_count; i++) {
      if (i > 0) jm_sb_append_cstr(sb, ", ");
      jm_sb_append_cstr(sb, m->provides[i].service);
      jm_sb_append_cstr(sb, " with [");
      for (int32_t j = 0; j < m->provides[i].provider_count; j++) {
        if (j > 0) jm_sb_append_cstr(sb, ", ");
        jm_sb_append_cstr(sb, m->provides[i].providers[j]);
      }
      jm_sb_append_cstr(sb, "]");
    }
    jm_sb_append_cstr(sb, "]");
  }
  jm_sb_append_cstr(sb, " }");
  return jc_sb_to_string(sb);
}

int32_t jc_md_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int32_t ia = jm_descriptor_meta(a), ib = jm_descriptor_meta(b);
  return ia == ib;
}
int32_t jc_md_hashCode(int64_t d) { return jm_descriptor_meta(d) * 31 + 7; }
int32_t jc_md_compareTo(int64_t a, int64_t b) {
  return jc_str_compareTo(jc_md_name(a), jc_md_name(b));
}

/* ---- Version ---- */

int64_t jc_mdver_parse(int64_t str) {
  if (str == 0) { jc_throw_null(); return 0; }
  char *s = jm_utf8(str);
  if (s == NULL || s[0] == '\0') {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "empty version");
    return 0;
  }
  return jm_version_obj(s);
}

int64_t jc_mdver_toString(int64_t o) {
  if (o == 0) { jc_throw_null(); return 0; }
  const char *s = *(const char **)((char *)(intptr_t)o + 8);
  return jm_str(s);
}
int32_t jc_mdver_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  const char *sa = *(const char **)((char *)(intptr_t)a + 8);
  const char *sb = *(const char **)((char *)(intptr_t)b + 8);
  return jm_str_eq(sa, sb);
}
int32_t jc_mdver_hashCode(int64_t o) {
  if (o == 0) return 0;
  return jm_str_hash(*(const char **)((char *)(intptr_t)o + 8));
}
int32_t jc_mdver_compareTo(int64_t a, int64_t b) {
  if (a == 0 || b == 0) { jc_throw_null(); return 0; }
  const char *sa = *(const char **)((char *)(intptr_t)a + 8);
  const char *sb = *(const char **)((char *)(intptr_t)b + 8);
  int32_t r = strcmp(sa ? sa : "", sb ? sb : "");
  return r < 0 ? -1 : (r > 0 ? 1 : 0);
}

/* ---- enums ---- */

int64_t jc_module_mod_enum(int32_t kind, int32_t ord) {
  static const char *mod_names[] = {"OPEN", "AUTOMATIC", "SYNTHETIC", "MANDATED"};
  static const char *req_names[] = {"TRANSITIVE", "STATIC", "SYNTHETIC", "MANDATED"};
  static const char *exp_names[] = {"SYNTHETIC", "MANDATED"};
  const char **cache = NULL;
  const char *cls = NULL;
  const char **names = NULL;
  int32_t count = 0;
  if (kind == 0) {
    cache = NULL;
    cls = "java/lang/module/ModuleDescriptor$Modifier";
    names = mod_names;
    count = 4;
  } else if (kind == 1) {
    cls = "java/lang/module/ModuleDescriptor$Requires$Modifier";
    names = req_names;
    count = 4;
  } else if (kind == 2) {
    cls = "java/lang/module/ModuleDescriptor$Exports$Modifier";
    names = exp_names;
    count = 2;
  } else {
    cls = "java/lang/module/ModuleDescriptor$Opens$Modifier";
    names = exp_names;
    count = 2;
  }
  if (ord < 0 || ord >= count) ord = 0;
  int64_t *slot = NULL;
  if (kind == 0) slot = &g_enum_modifier[ord];
  else if (kind == 1) slot = &g_enum_req_modifier[ord];
  else if (kind == 2) slot = &g_enum_exp_modifier[ord];
  else slot = &g_enum_open_modifier[ord];
  if (*slot != 0) return *slot;
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum_init(o, jm_str(names[ord]), ord);
  *slot = o;
  (void)cache;
  return o;
}

/* ------------------------------------------------------- layers/configs */

static int64_t jm_config_new(int32_t count, int32_t *mods, int64_t parents_obj) {
  jc_config_state *st = (jc_config_state *)GC_MALLOC(sizeof(jc_config_state));
  memset(st, 0, sizeof *st);
  st->id = g_next_config_id++;
  st->module_count = count;
  st->modules = mods;
  st->parents_obj = parents_obj;
  int64_t o = jm_obj_new("java/lang/module/Configuration");
  if (o == 0) return 0;
  st->obj = o;
  *(jc_config_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

static jc_config_state *jm_config_of(int64_t o) {
  if (o == 0) { jc_throw_null(); return NULL; }
  jc_config_state *st = *(jc_config_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static int64_t jm_empty_config_obj(void) {
  if (g_empty_config != 0) return g_empty_config;
  int64_t parents = jm_list_new();
  g_empty_config = jm_config_new(0, NULL, parents);
  return g_empty_config;
}

static int64_t jm_layer_create(int32_t id, int32_t count, const int32_t *mods,
                               int64_t parents_obj, int64_t loader_obj, int64_t config_obj) {
  jc_layer_state *st = (jc_layer_state *)GC_MALLOC(sizeof(jc_layer_state));
  memset(st, 0, sizeof *st);
  st->id = id;
  st->module_count = count;
  if (count > 0) {
    st->modules = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)count);
    memcpy(st->modules, mods, sizeof(int32_t) * (size_t)count);
    st->module_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)count);
  }
  st->parents_obj = parents_obj;
  st->loader_obj = loader_obj;
  st->config_obj = config_obj;
  st->next = g_layers;
  g_layers = st;
  return jm_layer_obj_for(st);
}

static int32_t jm_config_has_meta(jc_config_state *cs, int32_t idx) {
  if (cs == NULL) return 0;
  for (int32_t i = 0; i < cs->module_count; i++) if (cs->modules[i] == idx) return 1;
  return 0;
}

static void jm_collect_parent_configs(jc_config_state *cs, int32_t *covered, int32_t *n, int32_t max) {
  if (cs == NULL || cs->parents_obj == 0) return;
  int64_t it = jc_coll_iterator(cs->parents_obj);
  while (it != 0 && jc_iter_hasNext(it)) {
    int64_t pc = jc_iter_next(it);
    if (pc == 0) continue;
    jc_config_state *ps = *(jc_config_state **)((char *)(intptr_t)pc + 8);
    if (ps == NULL) continue;
    for (int32_t j = 0; j < ps->module_count && *n < max; j++) {
      int32_t idx = ps->modules[j];
      int32_t seen = 0;
      for (int32_t k = 0; k < *n; k++) if (covered[k] == idx) seen = 1;
      if (!seen) covered[(*n)++] = idx;
    }
    jm_collect_parent_configs(ps, covered, n, max);
  }
}

static int64_t jm_config_find_in_chain(int64_t cfg_obj, int32_t idx, int64_t *out_cfg) {
  if (cfg_obj == 0) return 0;
  jc_config_state *cs = *(jc_config_state **)((char *)(intptr_t)cfg_obj + 8);
  if (cs == NULL) return 0;
  for (int32_t i = 0; i < cs->module_count; i++) {
    if (cs->modules[i] == idx) {
      (void)jc_config_modules(cfg_obj);
      if (out_cfg) *out_cfg = cfg_obj;
      return cs->rm_objs[i];
    }
  }
  if (cs->parents_obj != 0) {
    int64_t it = jc_coll_iterator(cs->parents_obj);
    while (it != 0 && jc_iter_hasNext(it)) {
      int64_t r = jm_config_find_in_chain(jc_iter_next(it), idx, out_cfg);
      if (r != 0) return r;
    }
  }
  return 0;
}

int64_t jc_layer_boot(void) {
  if (g_boot_layer != 0) return g_boot_layer;
  int32_t *mods = NULL;
  int32_t n = 0;
  if (g_module_count > 0) {
    mods = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)g_module_count);
    for (int32_t i = 0; i < g_module_count; i++) {
      if (g_modules[i].boot) mods[n++] = i;
    }
  }
  int64_t parents = jm_list_new();
  /* Boot layer's parent is the empty layer, matching HotSpot. */
  jc_list_add(parents, jc_layer_empty());
  int32_t *cfgmods = n > 0 ? (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n) : NULL;
  if (n > 0) memcpy(cfgmods, mods, sizeof(int32_t) * (size_t)n);
  int64_t config = jm_config_new(n, cfgmods, jm_list_new());
  g_boot_layer = jm_layer_create(0, n, mods, parents, 0, config);
  return g_boot_layer;
}

int64_t jc_layer_empty(void) {
  if (g_empty_layer != 0) return g_empty_layer;
  int64_t parents = jm_list_new();
  int64_t config = jm_empty_config_obj();
  g_empty_layer = jm_layer_create(-1, 0, NULL, parents, 0, config);
  return g_empty_layer;
}

int64_t jc_layer_configuration(int64_t o) {
  jc_layer_state *st = jm_layer_of(o);
  if (st->config_obj == 0) st->config_obj = jm_empty_config_obj();
  return st->config_obj;
}

int64_t jc_layer_parents(int64_t o) {
  jc_layer_state *st = jm_layer_of(o);
  return st->parents_obj != 0 ? st->parents_obj : jm_list_new();
}

int64_t jc_layer_modules(int64_t o) {
  jc_layer_state *st = jm_layer_of(o);
  int64_t set = jm_set_new();
  if (st->id == 0) {
    for (int32_t i = 0; i < st->module_count; i++) {
      jc_set_add(set, jm_boot_module_obj(st->modules[i]));
    }
  } else {
    for (int32_t i = 0; i < st->module_count; i++) {
      int32_t idx = st->modules[i];
      if (st->module_objs[i] == 0) st->module_objs[i] = jm_module_obj_for_layer(idx, st);
      jc_set_add(set, st->module_objs[i]);
    }
  }
  return set;
}

int64_t jc_layer_findModule(int64_t o, int64_t name) {
  jc_layer_state *st = jm_layer_of(o);
  if (name == 0) jc_throw_null();
  char *n = jm_utf8(name);
  for (int32_t i = 0; i < st->module_count; i++) {
    int32_t idx = st->modules[i];
    jc_module_meta *m = jm_meta(idx);
    if (m != NULL && jm_str_eq(m->name, n)) {
      int64_t mo = st->id == 0 ? jm_boot_module_obj(idx) : (st->module_objs[i] ? st->module_objs[i] : (st->module_objs[i] = jm_module_obj_for_layer(idx, st)));
      return jc_optional_of(mo);
    }
  }
  if (st->parents_obj != 0) {
    int64_t it = jc_coll_iterator(st->parents_obj);
    while (it != 0 && jc_iter_hasNext(it)) {
      int64_t found = jc_layer_findModule(jc_iter_next(it), name);
      if (jc_optional_isPresent(found)) return found;
    }
  }
  return jc_optional_empty();
}

int64_t jc_layer_findLoader(int64_t o, int64_t name) {
  jc_layer_state *st = jm_layer_of(o);
  if (name == 0) jc_throw_null();
  char *n = jm_utf8(name);
  for (int32_t i = 0; i < st->module_count; i++) {
    int32_t idx = st->modules[i];
    jc_module_meta *m = jm_meta(idx);
    if (m == NULL || !jm_str_eq(m->name, n)) continue;
    if (m->jdk) return 0;
    if (st->module_loaders != NULL && st->module_loaders[i] != 0) return st->module_loaders[i];
    if (st->loader_obj != 0) return st->loader_obj;
    return jc_classloader_getSystem();
  }
  if (st->parents_obj != 0) {
    int64_t it = jc_coll_iterator(st->parents_obj);
    while (it != 0 && jc_iter_hasNext(it)) {
      jc_layer_state *ps = jm_layer_of(jc_iter_next(it));
      for (int32_t j = 0; j < ps->module_count; j++) {
        jc_module_meta *m = jm_meta(ps->modules[j]);
        if (m != NULL && jm_str_eq(m->name, n)) {
          if (m->jdk) return 0;
          if (ps->module_loaders != NULL && ps->module_loaders[j] != 0) return ps->module_loaders[j];
          if (ps->loader_obj != 0) return ps->loader_obj;
          return jc_classloader_getSystem();
        }
      }
    }
  }
  return jm_throw("java/lang/IllegalArgumentException", "module not found in layer");
}

int64_t jc_layer_toString(int64_t o) {
  jc_layer_state *st = jm_layer_of(o);
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < st->module_count; i++) {
    jc_module_meta *m = jm_meta(st->modules[i]);
    if (m == NULL) continue;
    if (i > 0) jm_sb_append_cstr(sb, ", ");
    jm_sb_append_cstr(sb, m->name);
  }
  return jc_sb_to_string(sb);
}

static int64_t jm_new_layer_loader(int64_t parent) {
  if (parent == 0) parent = jc_classloader_getSystem();
  int64_t o = jm_obj_new("java/lang/ClassLoader");
  if (o == 0) return parent;
  jc_classloader_init_parent(o, parent);
  return o;
}

static void jm_bind_pkg(int64_t loader, const char *pkg, int64_t module_obj) {
  if (pkg == NULL || module_obj == 0) return;
  jc_loader_state *st = jc_classloader_state_for(loader, 1);
  if (st == NULL) return;
  jc_pkg_binding *b = (jc_pkg_binding *)GC_MALLOC(sizeof(jc_pkg_binding));
  b->pkg = jm_dup(pkg);
  b->module_obj = module_obj;
  b->next = (jc_pkg_binding *)jc_loader_aux_get(st, JC_LOADER_AUX_PKG_MODULES);
  jc_loader_aux_set(st, JC_LOADER_AUX_PKG_MODULES, b);
}

static int64_t jm_pkg_module_for(int64_t loader, const char *pkg) {
  jc_loader_state *st = jc_classloader_state_for(loader, 0);
  for (jc_pkg_binding *b = (jc_pkg_binding *)jc_loader_aux_get(st, JC_LOADER_AUX_PKG_MODULES);
       b != NULL; b = b->next) {
    if (jm_str_eq(b->pkg, pkg)) return b->module_obj;
  }
  return 0;
}

static int64_t jm_url_for_location(const char *path) {
  jc_class *k = jc_class_for_name("java/net/URL");
  if (k == NULL) return 0;
  size_t n = strlen(path) + 8;
  char *spec = (char *)GC_MALLOC(n);
  snprintf(spec, n, "file:%s", path);
  int64_t o = jm_obj_new("java/net/URL");
  if (o == 0) return 0;
  jc_url_init(o, jm_str(spec));
  return o;
}

static int64_t jm_loader_for_modules(jc_config_state *cs, int32_t single, int64_t parent) {
  int32_t capacity = single >= 0 ? 1 : (cs != NULL ? cs->module_count : 0);
  int64_t *urls = capacity > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)capacity) : NULL;
  int32_t n = 0;
  if (cs != NULL) {
    for (int32_t i = 0; i < cs->module_count; i++) {
      if (single >= 0 && i != single) continue;
      jc_module_meta *m = jm_meta(cs->modules[i]);
      if (m != NULL && m->location != NULL) {
        int64_t url = jm_url_for_location(m->location);
        if (url != 0 && n < capacity) urls[n++] = url;
      }
    }
  }
  if (n > 0) {
    jc_class *arrk = jc_class_for_name("[Ljava/net/URL;");
    if (arrk != NULL) {
      jc_array *arr = (jc_array *)jc_newarray(arrk, n, 8);
      for (int32_t i = 0; i < n; i++) ((int64_t *)arr->data)[i] = urls[i];
      int64_t actual_parent = parent != 0 ? parent : jc_classloader_getSystem();
      int64_t loader = jc_urlclassloader_newInstance_parent((int64_t)(intptr_t)arr, actual_parent);
      if (loader != 0) {
        jc_classloader_set_module_loader(loader);
        return loader;
      }
    }
  }
  return jm_new_layer_loader(parent);
}

static int64_t jm_layer_from_config_parents(int64_t parents, int64_t cf, int64_t loader, int32_t many) {
  jc_config_state *cs = jm_config_of(cf);
  int32_t id = g_next_layer_id++;
  int64_t parents_obj = parents != 0 ? parents : jm_list_new();
  int64_t shared = 0;
  if (cs->module_count > 0 && !many) shared = jm_loader_for_modules(cs, -1, loader);
  else if (cs->module_count == 0) shared = loader != 0 ? loader : jc_classloader_getSystem();
  int64_t layer_obj = jm_layer_create(id, cs->module_count, cs->modules, parents_obj, shared, cf);
  jc_layer_state *st = jm_layer_of(layer_obj);
  if (st->module_count > 0) {
    if (st->module_objs == NULL) st->module_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)st->module_count);
    if (many) st->module_loaders = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)st->module_count);
  }
  for (int32_t i = 0; i < cs->module_count; i++) {
    int32_t idx = cs->modules[i];
    int64_t ld = shared;
    if (many) {
      ld = jm_loader_for_modules(cs, i, loader);
      if (st->module_loaders != NULL) st->module_loaders[i] = ld;
    }
    int64_t mod = st->module_objs != NULL ? st->module_objs[i] : 0;
    if (mod == 0) {
      mod = jm_module_obj_for_layer(idx, st);
      if (st->module_objs != NULL) st->module_objs[i] = mod;
    }
    jc_module_meta *m = jm_meta(idx);
    if (m != NULL) {
      for (int32_t p = 0; p < m->package_count; p++) jm_bind_pkg(ld, m->packages[p], mod);
    }
  }
  return layer_obj;
}

static int64_t jm_layer_from_config(int64_t parent_layer_obj, int64_t cf, int64_t loader, int32_t many) {
  int64_t parents = jm_list_new();
  if (parent_layer_obj != 0) jc_list_add(parents, parent_layer_obj);
  return jm_layer_from_config_parents(parents, cf, loader, many);
}

static int64_t jm_controller_for_layer(int64_t layer) {
  jc_layer_state *st = jm_layer_of(layer);
  if (st->controller_obj != 0) return st->controller_obj;
  int64_t c = jm_obj_new("java/lang/ModuleLayer$Controller");
  if (c == 0) return 0;
  *(int64_t *)((char *)(intptr_t)c + 8) = layer;
  st->controller_obj = c;
  return c;
}

int64_t jc_layer_define_one(int64_t o, int64_t cf, int64_t loader) {
  return jm_layer_from_config(o, cf, loader, 0);
}

int64_t jc_layer_define_many(int64_t o, int64_t cf, int64_t loader) {
  return jm_layer_from_config(o, cf, loader, 1);
}

int64_t jc_layer_define_one_static(int64_t cf, int64_t parents, int64_t loader) {
  return jm_controller_for_layer(jm_layer_from_config_parents(parents, cf, loader, 0));
}

int64_t jc_layer_define_many_static(int64_t cf, int64_t parents, int64_t loader) {
  return jm_controller_for_layer(jm_layer_from_config_parents(parents, cf, loader, 1));
}

int64_t jc_layer_controller_layer(int64_t o) {
  if (o == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int64_t jc_layer_controller_addReads(int64_t ctrl, int64_t src, int64_t tgt) {
  jc_module_addReads(src, tgt);
  return ctrl;
}

int64_t jc_layer_controller_addExports(int64_t ctrl, int64_t src, int64_t pkg, int64_t tgt) {
  jc_module_addExports(src, pkg, tgt);
  return ctrl;
}

int64_t jc_layer_controller_addOpens(int64_t ctrl, int64_t src, int64_t pkg, int64_t tgt) {
  jc_module_addOpens(src, pkg, tgt);
  return ctrl;
}

/* ---- Configuration ---- */

static int32_t jm_finder_has_meta(int64_t mf, int32_t idx);

int64_t jc_config_empty(void) { return jm_empty_config_obj(); }

static int64_t jm_config_resolve_impl(int64_t before, int64_t parents, int64_t after, int64_t roots, int32_t bind) {
  (void)before;
  (void)bind;
  int64_t parent_list = parents != 0 ? parents : jm_list_new();
  int32_t selected[4096];
  int32_t sel_count = 0;
  int32_t covered[4096];
  int32_t covered_count = 0;
  char *root_names[256];
  int32_t root_count = 0;
  if (parent_list != 0) {
    int64_t pit = jc_coll_iterator(parent_list);
    while (pit != 0 && jc_iter_hasNext(pit)) {
      int64_t pc = jc_iter_next(pit);
      if (pc == 0) continue;
      jc_config_state *ps = *(jc_config_state **)((char *)(intptr_t)pc + 8);
      if (ps == NULL) continue;
      for (int32_t j = 0; j < ps->module_count && covered_count < 4096; j++) {
        int32_t idx = ps->modules[j];
        int32_t seen = 0;
        for (int32_t k = 0; k < covered_count; k++) if (covered[k] == idx) seen = 1;
        if (!seen) covered[covered_count++] = idx;
      }
      jm_collect_parent_configs(ps, covered, &covered_count, 4096);
    }
  }
  if (roots != 0) {
    int64_t rit = jc_coll_iterator(roots);
    while (rit != 0 && jc_iter_hasNext(rit)) {
      int64_t v = jc_iter_next(rit);
      if (v != 0 && root_count < 256) root_names[root_count++] = jm_utf8(v);
    }
  }
  int32_t queue[4096];
  int32_t qn = 0;
  for (int32_t i = 0; i < root_count; i++) {
    int32_t idx = jm_find_meta(root_names[i]);
    if (idx < 0 || (!jm_finder_has_meta(before, idx) && !jm_finder_has_meta(after, idx))) {
      jm_throw("java/lang/IllegalArgumentException", "module not found");
      return 0;
    }
    int32_t in_parent = 0;
    for (int32_t j = 0; j < covered_count; j++) if (covered[j] == idx) in_parent = 1;
    if (in_parent) continue;
    int32_t present = 0;
    for (int32_t j = 0; j < sel_count; j++) if (selected[j] == idx) present = 1;
    if (!present) { selected[sel_count++] = idx; queue[qn++] = idx; }
  }
  while (qn > 0) {
    int32_t idx = queue[--qn];
    jc_module_meta *m = jm_meta(idx);
    if (m == NULL) continue;
    for (int32_t i = 0; i < m->require_count; i++) {
      int32_t ri = jm_find_meta(m->requires[i].module);
      int32_t in_parent = 0;
      if (ri >= 0) {
        for (int32_t j = 0; j < covered_count; j++) if (covered[j] == ri) in_parent = 1;
      }
      if (in_parent) continue;
      int32_t available = ri >= 0 && (jm_finder_has_meta(before, ri) || jm_finder_has_meta(after, ri));
      if (!available) {
        if (m->requires[i].flags & 0x40) continue;
        jm_throw("java/lang/IllegalArgumentException", "required module not found");
        return 0;
      }
      int32_t present = 0;
      for (int32_t j = 0; j < sel_count; j++) if (selected[j] == ri) present = 1;
      if (!present) { selected[sel_count++] = ri; queue[qn++] = ri; }
    }
  }
  int32_t *mods = sel_count > 0 ? (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)sel_count) : NULL;
  memcpy(mods, selected, sizeof(int32_t) * (size_t)sel_count);
  return jm_config_new(sel_count, mods, parent_list);
}

int64_t jc_config_resolve3(int64_t before, int64_t after, int64_t roots) {
  return jm_config_resolve_impl(before, 0, after, roots, 0);
}
int64_t jc_config_resolve4(int64_t before, int64_t parents, int64_t after, int64_t roots) {
  return jm_config_resolve_impl(before, parents, after, roots, 0);
}
int64_t jc_config_resolve_and_bind3(int64_t before, int64_t after, int64_t roots) {
  return jm_config_resolve_impl(before, 0, after, roots, 1);
}
int64_t jc_config_resolve_and_bind4(int64_t before, int64_t parents, int64_t after, int64_t roots) {
  return jm_config_resolve_impl(before, parents, after, roots, 1);
}

int64_t jc_config_parents(int64_t o) {
  jc_config_state *st = jm_config_of(o);
  return st->parents_obj != 0 ? st->parents_obj : jm_list_new();
}

int64_t jc_config_modules(int64_t o) {
  jc_config_state *st = jm_config_of(o);
  int64_t set = jm_set_new();
  if (st->rm_objs == NULL && st->module_count > 0) {
    st->rm_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)st->module_count);
  }
  for (int32_t i = 0; i < st->module_count; i++) {
    if (st->rm_objs[i] == 0) {
      jc_rm_state *rm = (jc_rm_state *)GC_MALLOC(sizeof(jc_rm_state));
      memset(rm, 0, sizeof *rm);
      rm->config_obj = o;
      rm->meta = st->modules[i];
      int64_t ro = jm_obj_new("java/lang/module/ResolvedModule");
      rm->obj = ro;
      *(jc_rm_state **)((char *)(intptr_t)ro + 8) = rm;
      st->rm_objs[i] = ro;
    }
    jc_set_add(set, st->rm_objs[i]);
  }
  return set;
}

int64_t jc_config_findModule(int64_t o, int64_t name) {
  jm_config_of(o);
  if (name == 0) jc_throw_null();
  char *n = jm_utf8(name);
  int32_t idx = jm_find_meta(n);
  if (idx < 0) return jc_optional_empty();
  int64_t found_cfg = 0;
  int64_t rm = jm_config_find_in_chain(o, idx, &found_cfg);
  if (rm != 0) return jc_optional_of(rm);
  return jc_optional_empty();
}

int64_t jc_config_toString(int64_t o) {
  jc_config_state *st = jm_config_of(o);
  int64_t sb = jc_sb_new();
  jm_sb_append_cstr(sb, "Configuration[");
  for (int32_t i = 0; i < st->module_count; i++) {
    jc_module_meta *m = jm_meta(st->modules[i]);
    if (m == NULL) continue;
    if (i > 0) jm_sb_append_cstr(sb, ", ");
    jm_sb_append_cstr(sb, m->name);
  }
  jm_sb_append_cstr(sb, "]");
  return jc_sb_to_string(sb);
}

/* ---- ResolvedModule / ModuleReference ---- */

static jc_rm_state *jm_rm_of(int64_t o) {
  if (o == 0) { jc_throw_null(); return NULL; }
  jc_rm_state *st = *(jc_rm_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

int64_t jc_rm_configuration(int64_t o) { return jm_rm_of(o)->config_obj; }
int64_t jc_rm_name(int64_t o) {
  jc_rm_state *st = jm_rm_of(o);
  jc_module_meta *m = jm_meta(st->meta);
  return jm_str(m != NULL ? m->name : "");
}
int64_t jc_rm_reference(int64_t o) {
  jc_rm_state *st = jm_rm_of(o);
  if (st->ref_obj != 0) return st->ref_obj;
  jc_mref_state *rs = (jc_mref_state *)GC_MALLOC(sizeof(jc_mref_state));
  rs->meta = st->meta;
  int64_t ro = jm_obj_new("java/lang/module/ModuleReference");
  rs->obj = ro;
  *(jc_mref_state **)((char *)(intptr_t)ro + 8) = rs;
  st->ref_obj = ro;
  return ro;
}
int64_t jc_rm_reads(int64_t o) {
  jc_rm_state *st = jm_rm_of(o);
  int64_t set = jm_set_new();
  jc_module_meta *m = jm_meta(st->meta);
  if (m == NULL) return set;
  for (int32_t i = 0; i < m->read_count; i++) {
    int32_t ti = m->read_indices[i];
    int64_t found_cfg = 0;
    int64_t rmod = jm_config_find_in_chain(st->config_obj, ti, &found_cfg);
    if (rmod != 0) jc_set_add(set, rmod);
  }
  return set;
}
int64_t jc_rm_toString(int64_t o) {
  jc_rm_state *st = jm_rm_of(o);
  jc_module_meta *m = jm_meta(st->meta);
  return jm_str(m != NULL ? m->name : "");
}
int32_t jc_rm_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_rm_state *sa = jm_rm_of(a), *sb = jm_rm_of(b);
  return sa->config_obj == sb->config_obj && sa->meta == sb->meta;
}
int32_t jc_rm_hashCode(int64_t o) {
  jc_rm_state *st = jm_rm_of(o);
  return st->meta * 31 + (int32_t)((uintptr_t)st->config_obj >> 4);
}

int64_t jc_mref_descriptor(int64_t o) {
  if (o == 0) { jc_throw_null(); return 0; }
  jc_mref_state *rs = *(jc_mref_state **)((char *)(intptr_t)o + 8);
  if (rs == NULL) jc_throw_null();
  return jm_descriptor_obj(rs->meta);
}
int64_t jc_mref_location(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_mref_state *rs = *(jc_mref_state **)((char *)(intptr_t)o + 8);
  jc_module_meta *m = jm_meta(rs != NULL ? rs->meta : -1);
  if (m == NULL || m->location == NULL) return jc_optional_empty();
  return jc_optional_of(jm_str(m->location));
}
int64_t jc_mref_toString(int64_t o) {
  if (o == 0) { jc_throw_null(); return 0; }
  jc_mref_state *rs = *(jc_mref_state **)((char *)(intptr_t)o + 8);
  jc_module_meta *m = jm_meta(rs != NULL ? rs->meta : -1);
  return jm_str(m != NULL ? m->name : "");
}


/* ------------------------------------------------ runtime module-info scan */

typedef struct jm_cp_entry {
  const uint8_t *data;
  int32_t len;
  uint8_t tag;
  uint16_t ref1;
} jm_cp_entry;

static uint16_t jm_rd16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t jm_rd32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

static char *jm_cp_str(const jm_cp_entry *cp, int32_t cp_count, int32_t idx) {
  if (idx <= 0 || idx >= cp_count) return NULL;
  if (cp[idx].tag == 19 || cp[idx].tag == 20 || cp[idx].tag == 7 || cp[idx].tag == 8) {
    idx = cp[idx].ref1;
    if (idx <= 0 || idx >= cp_count) return NULL;
  }
  if (cp[idx].tag != 1) return NULL;
  return jm_strdup((const char *)cp[idx].data, (size_t)cp[idx].len);
}

static void jm_meta_add_package(jc_module_meta *m, const char *pkg) {
  if (m == NULL || pkg == NULL || pkg[0] == '\0') return;
  for (int32_t i = 0; i < m->package_count; i++) {
    if (jm_str_eq(m->packages[i], pkg)) return;
  }
  const char **grown = (const char **)GC_MALLOC(sizeof(char *) * (size_t)(m->package_count + 1));
  if (m->package_count > 0) memcpy(grown, m->packages, sizeof(char *) * (size_t)m->package_count);
  grown[m->package_count++] = pkg;
  m->packages = grown;
}

static jc_module_meta *jm_parse_module_info(const uint8_t *b, int32_t len,
                                            const char *location) {
  if (len < 10 || b[0] != 0xCA || b[1] != 0xFE || b[2] != 0xBA || b[3] != 0xBE) return NULL;
  int32_t pos = 8;
  int32_t cp_count = jm_rd16(b + pos); pos += 2;
  if (cp_count <= 0) return NULL;
  jm_cp_entry *cp = (jm_cp_entry *)GC_MALLOC(sizeof(jm_cp_entry) * (size_t)cp_count);
  memset(cp, 0, sizeof(jm_cp_entry) * (size_t)cp_count);
  for (int32_t i = 1; i < cp_count; i++) {
    if (pos >= len) return NULL;
    uint8_t tag = b[pos++];
    cp[i].tag = tag;
    switch (tag) {
    case 1: {
      if (pos + 2 > len) return NULL;
      int32_t l = jm_rd16(b + pos); pos += 2;
      if (pos + l > len) return NULL;
      cp[i].data = b + pos; cp[i].len = l; pos += l;
      break;
    }
    case 3: case 4: pos += 4; break;
    case 5: case 6: pos += 8; i++; break;
    case 7: case 8: case 16: case 19: case 20:
      if (pos + 2 > len) return NULL;
      cp[i].ref1 = jm_rd16(b + pos); pos += 2; break;
    case 9: case 10: case 11: case 12: case 17: case 18:
      if (pos + 4 > len) return NULL;
      cp[i].ref1 = jm_rd16(b + pos);
      pos += 4; break;
    case 15: pos += 3; break;
    default: return NULL;
    }
  }
  if (pos + 8 > len) return NULL;
  pos += 6; /* access, this, super */
  int32_t ic = jm_rd16(b + pos); pos += 2 + ic * 2;
  if (pos + 2 > len) return NULL;
  int32_t fc = jm_rd16(b + pos); pos += 2;
  for (int32_t i = 0; i < fc; i++) {
    if (pos + 6 > len) return NULL;
    pos += 6;
    int32_t ac = jm_rd16(b + pos); pos += 2;
    for (int32_t a = 0; a < ac; a++) {
      if (pos + 6 > len) return NULL;
      pos += 2;
      uint32_t al = jm_rd32(b + pos); pos += 4;
      if (al > (uint32_t)(len - pos)) return NULL;
      pos += (int32_t)al;
    }
  }
  if (pos + 2 > len) return NULL;
  int32_t mc = jm_rd16(b + pos); pos += 2;
  for (int32_t i = 0; i < mc; i++) {
    if (pos + 6 > len) return NULL;
    pos += 6;
    int32_t ac = jm_rd16(b + pos); pos += 2;
    for (int32_t a = 0; a < ac; a++) {
      if (pos + 6 > len) return NULL;
      pos += 2;
      uint32_t al = jm_rd32(b + pos); pos += 4;
      if (al > (uint32_t)(len - pos)) return NULL;
      pos += (int32_t)al;
    }
  }
  if (pos + 2 > len) return NULL;
  int32_t attr_count = jm_rd16(b + pos); pos += 2;

  jc_module_meta *m = (jc_module_meta *)GC_MALLOC(sizeof(jc_module_meta));
  memset(m, 0, sizeof *m);
  m->location = jm_dup(location);
  for (int32_t a = 0; a < attr_count; a++) {
    if (pos + 6 > len) break;
    int32_t an = jm_rd16(b + pos); pos += 2;
    uint32_t al = jm_rd32(b + pos); pos += 4;
    if (al > (uint32_t)(len - pos)) break;
    const uint8_t *ap = b + pos;
    int32_t al_i = (int32_t)al;
    char *aname = jm_cp_str(cp, cp_count, an);
    if (aname != NULL && strcmp(aname, "Module") == 0 && al_i >= 8) {
      int32_t q = 0;
      int32_t mod_idx = jm_rd16(ap + q); q += 2;
      uint16_t flags = jm_rd16(ap + q); q += 2;
      int32_t ver_idx = jm_rd16(ap + q); q += 2;
      m->name = jm_cp_str(cp, cp_count, mod_idx);
      m->flags = flags;
      m->version = jm_cp_str(cp, cp_count, ver_idx);
      if (q + 2 <= al_i) {
        int32_t rc = jm_rd16(ap + q); q += 2;
        if (rc > 0) m->requires = (jc_mod_req *)GC_MALLOC(sizeof(jc_mod_req) * (size_t)rc);
        for (int32_t i = 0; i < rc && q + 6 <= al_i; i++) {
          int32_t rn = jm_rd16(ap + q);
          uint16_t rf = jm_rd16(ap + q + 2);
          int32_t rv = jm_rd16(ap + q + 4);
          q += 6;
          jc_mod_req *r = &m->requires[m->require_count++];
          memset(r, 0, sizeof *r);
          r->module = jm_cp_str(cp, cp_count, rn);
          r->flags = rf;
          r->version = jm_cp_str(cp, cp_count, rv);
        }
      }
      if (q + 2 <= al_i) {
        int32_t ec = jm_rd16(ap + q); q += 2;
        if (ec > 0) m->exports = (jc_mod_export *)GC_MALLOC(sizeof(jc_mod_export) * (size_t)ec);
        for (int32_t i = 0; i < ec && q + 6 <= al_i; i++) {
          int32_t pn = jm_rd16(ap + q);
          uint16_t ef = jm_rd16(ap + q + 2);
          int32_t tc = jm_rd16(ap + q + 4);
          q += 6;
          jc_mod_export *e = &m->exports[m->export_count++];
          memset(e, 0, sizeof *e);
          char *pkg = jm_cp_str(cp, cp_count, pn);
          e->package = jm_internal_to_dotted(pkg);
          e->flags = ef;
          if (tc > 0) {
            e->targets = (const char **)GC_MALLOC(sizeof(char *) * (size_t)tc);
            for (int32_t t = 0; t < tc && q + 2 <= al_i; t++) {
              int32_t tn = jm_rd16(ap + q); q += 2;
              e->targets[e->target_count++] = jm_cp_str(cp, cp_count, tn);
            }
          }
          jm_meta_add_package(m, e->package);
        }
      }
      if (q + 2 <= al_i) {
        int32_t oc = jm_rd16(ap + q); q += 2;
        if (oc > 0) m->opens = (jc_mod_export *)GC_MALLOC(sizeof(jc_mod_export) * (size_t)oc);
        for (int32_t i = 0; i < oc && q + 6 <= al_i; i++) {
          int32_t pn = jm_rd16(ap + q);
          uint16_t of = jm_rd16(ap + q + 2);
          int32_t tc = jm_rd16(ap + q + 4);
          q += 6;
          jc_mod_export *e = &m->opens[m->open_count++];
          memset(e, 0, sizeof *e);
          char *pkg = jm_cp_str(cp, cp_count, pn);
          e->package = jm_internal_to_dotted(pkg);
          e->flags = of;
          if (tc > 0) {
            e->targets = (const char **)GC_MALLOC(sizeof(char *) * (size_t)tc);
            for (int32_t t = 0; t < tc && q + 2 <= al_i; t++) {
              int32_t tn = jm_rd16(ap + q); q += 2;
              e->targets[e->target_count++] = jm_cp_str(cp, cp_count, tn);
            }
          }
          jm_meta_add_package(m, e->package);
        }
      }
      if (q + 2 <= al_i) {
        int32_t uc = jm_rd16(ap + q); q += 2;
        if (uc > 0) m->uses = (const char **)GC_MALLOC(sizeof(char *) * (size_t)uc);
        for (int32_t i = 0; i < uc && q + 2 <= al_i; i++) {
          int32_t un = jm_rd16(ap + q); q += 2;
          char *cls = jm_cp_str(cp, cp_count, un);
          m->uses[m->use_count++] = jm_internal_to_dotted(cls);
        }
      }
      if (q + 2 <= al_i) {
        int32_t pc = jm_rd16(ap + q); q += 2;
        if (pc > 0) m->provides = (jc_mod_provide *)GC_MALLOC(sizeof(jc_mod_provide) * (size_t)pc);
        for (int32_t i = 0; i < pc && q + 4 <= al_i; i++) {
          int32_t sn = jm_rd16(ap + q);
          int32_t wc = jm_rd16(ap + q + 2);
          q += 4;
          jc_mod_provide *pr = &m->provides[m->provide_count++];
          memset(pr, 0, sizeof *pr);
          char *svc = jm_cp_str(cp, cp_count, sn);
          pr->service = jm_internal_to_dotted(svc);
          if (wc > 0) {
            pr->providers = (const char **)GC_MALLOC(sizeof(char *) * (size_t)wc);
            for (int32_t w = 0; w < wc && q + 2 <= al_i; w++) {
              int32_t wn = jm_rd16(ap + q); q += 2;
              char *impl = jm_cp_str(cp, cp_count, wn);
              pr->providers[pr->provider_count++] = jm_internal_to_dotted(impl);
            }
          }
        }
      }
    } else if (aname != NULL && strcmp(aname, "ModulePackages") == 0 && al_i >= 2) {
      int32_t pc = jm_rd16(ap);
      int32_t q = 2;
      for (int32_t i = 0; i < pc && q + 2 <= al_i; i++) {
        int32_t pn = jm_rd16(ap + q); q += 2;
        char *pkg = jm_cp_str(cp, cp_count, pn);
        jm_meta_add_package(m, jm_internal_to_dotted(pkg));
      }
    } else if (aname != NULL && strcmp(aname, "ModuleMainClass") == 0 && al_i >= 2) {
      int32_t ci = jm_rd16(ap);
      char *cls = jm_cp_str(cp, cp_count, ci);
      m->main_class = jm_internal_to_dotted(cls);
    }
    pos += al_i;
  }
  if (m->name == NULL) return NULL;
  return m;
}

static int32_t jm_add_runtime_meta(jc_module_meta *m) {
  if (m == NULL || m->name == NULL) return -1;
  int32_t existing = jm_find_meta(m->name);
  if (existing >= 0) return existing;
  /* Runtime-discovered modules get readable edges to themselves, java.base
   * and their requires closure; this mirrors the compiler-emitted graph. */
  int32_t extra = 2 + m->require_count;
  m->reads = (char **)GC_MALLOC(sizeof(char *) * (size_t)extra);
  int32_t rn = 0;
  m->reads[rn++] = jm_dup(m->name);
  m->reads[rn++] = jm_dup("java.base");
  for (int32_t i = 0; i < m->require_count; i++)
    if (m->requires[i].module != NULL) m->reads[rn++] = jm_dup(m->requires[i].module);
  m->read_count = rn;
  int32_t idx = g_module_count;
  jc_module_meta *grown = (jc_module_meta *)GC_MALLOC(sizeof(jc_module_meta) * (size_t)(g_module_count + 1));
  if (g_module_count > 0) memcpy(grown, g_modules, sizeof(jc_module_meta) * (size_t)g_module_count);
  m->index = idx;
  grown[idx] = *m;
  g_modules = grown;
  g_module_count++;
  g_modules[idx].read_indices = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(rn > 0 ? rn : 1));
  for (int32_t i = 0; i < rn; i++) g_modules[idx].read_indices[i] = jm_find_meta(g_modules[idx].reads[i]);
  return idx;
}

static uint8_t *jm_read_file_bytes(const char *path, int32_t *out_len) {
  *out_len = 0;
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz <= 0) { fclose(f); return NULL; }
  rewind(f);
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)sz);
  size_t got = fread(buf, 1, (size_t)sz, f);
  fclose(f);
  if ((long)got != sz) return NULL;
  *out_len = (int32_t)sz;
  return buf;
}

static int32_t jm_scan_location(const char *location) {
  if (location == NULL) return -1;
  struct stat st;
  if (stat(location, &st) != 0) return -1;
  if (S_ISDIR(st.st_mode)) {
    size_t n = strlen(location) + 20;
    char *path = (char *)GC_MALLOC(n);
    snprintf(path, n, "%s/module-info.class", location);
    int32_t len = 0;
    uint8_t *buf = jm_read_file_bytes(path, &len);
    if (buf == NULL) return -1;
    jc_module_meta *m = jm_parse_module_info(buf, len, location);
    return jm_add_runtime_meta(m);
  }
  if (S_ISREG(st.st_mode)) {
    int64_t bytes = jc_zip_read_entry_bytes(jm_str(location), jm_str("module-info.class"));
    if (bytes == 0) return -1;
    jc_array *arr = (jc_array *)(intptr_t)bytes;
    jc_module_meta *m = jm_parse_module_info((const uint8_t *)arr->data, arr->length, location);
    return jm_add_runtime_meta(m);
  }
  return -1;
}

static void jm_scan_path_add(const char *path, int32_t *mods, int32_t *count, int32_t max) {
  int32_t idx = jm_scan_location(path);
  if (idx < 0) {
    struct stat st;
    if (path == NULL || stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    DIR *d = opendir(path);
    if (d == NULL) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
      if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
      size_t n = strlen(path) + strlen(e->d_name) + 2;
      char *child = (char *)GC_MALLOC(n);
      snprintf(child, n, "%s/%s", path, e->d_name);
      int32_t ci = jm_scan_location(child);
      if (ci >= 0) {
        int32_t seen = 0;
        for (int32_t j = 0; j < *count; j++) if (mods[j] == ci) seen = 1;
        if (!seen && *count < max) mods[(*count)++] = ci;
      }
    }
    closedir(d);
    return;
  }
  int32_t seen = 0;
  for (int32_t j = 0; j < *count; j++) if (mods[j] == idx) seen = 1;
  if (!seen && *count < max) mods[(*count)++] = idx;
}

static char *jm_path_arg_utf8(int64_t item) {
  if (item == 0) return NULL;
  jc_class *k = jc_class_of(item);
  if (k != NULL && k->name != NULL) {
    if (strcmp(k->name, "java/lang/String") == 0) return jm_utf8(item);
    if (strstr(k->name, "Path") != NULL) return jm_utf8(jc_path_toString(item));
  }
  return jm_utf8(jc_obj_toString(item));
}

/* ---- ModuleFinder ---- */

static int32_t jm_finder_has_meta(int64_t mf, int32_t idx) {
  if (mf == 0) return 0;
  jc_finder_state *st = *(jc_finder_state **)((char *)(intptr_t)mf + 8);
  if (st == NULL) return 0;
  for (int32_t i = 0; i < st->count; i++) if (st->mods[i] == idx) return 1;
  return 0;
}

static int64_t jm_finder_new(int32_t count, const int32_t *mods) {
  jc_finder_state *st = (jc_finder_state *)GC_MALLOC(sizeof(jc_finder_state));
  st->id = 0;
  st->count = count;
  st->mods = NULL;
  if (count > 0) {
    st->mods = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)count);
    memcpy(st->mods, mods, sizeof(int32_t) * (size_t)count);
  }
  int64_t o = jm_obj_new("jc/ModuleFinderImpl");
  st->obj = o;
  *(jc_finder_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

int64_t jc_mf_ofSystem(void) {
  int32_t *mods = g_module_count > 0 ? (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)g_module_count) : NULL;
  int32_t n = 0;
  for (int32_t i = 0; i < g_module_count; i++) {
    if (g_modules[i].jdk) mods[n++] = i;
  }
  return jm_finder_new(n, mods);
}

int64_t jc_mf_of(int64_t paths) {
  int32_t mods[4096];
  int32_t n = 0;
  if (paths != 0) {
    jc_array *a = (jc_array *)(intptr_t)paths;
    int32_t len = a->length;
    for (int32_t i = 0; i < len; i++) {
      int64_t item = *(int64_t *)(a->data + (size_t)i * 8);
      char *p = jm_path_arg_utf8(item);
      if (p != NULL) jm_scan_path_add(p, mods, &n, 4096);
    }
  }
  return jm_finder_new(n, mods);
}

int64_t jc_mf_compose(int64_t finders) {
  int32_t mods[4096];
  int32_t n = 0;
  if (finders != 0) {
    jc_array *arr = (jc_array *)(intptr_t)finders;
    int32_t len = arr->length;
    for (int32_t x = 0; x < len; x++) {
      int64_t f = *(int64_t *)(arr->data + (size_t)x * 8);
      if (f == 0) continue;
      jc_finder_state *fs = *(jc_finder_state **)((char *)(intptr_t)f + 8);
      if (fs == NULL) continue;
      for (int32_t i = 0; i < fs->count && n < 4096; i++) {
        int32_t present = 0;
        for (int32_t j = 0; j < n; j++) if (mods[j] == fs->mods[i]) present = 1;
        if (!present) mods[n++] = fs->mods[i];
      }
    }
  }
  return jm_finder_new(n, mods);
}

int64_t jc_mf_find(int64_t mf, int64_t name) {
  if (mf == 0) jc_throw_null();
  if (name == 0) jc_throw_null();
  char *n = jm_utf8(name);
  int32_t idx = jm_find_meta(n);
  if (idx < 0 || !jm_finder_has_meta(mf, idx)) return jc_optional_empty();
  jc_mref_state *rs = (jc_mref_state *)GC_MALLOC(sizeof(jc_mref_state));
  rs->meta = idx;
  int64_t ro = jm_obj_new("java/lang/module/ModuleReference");
  rs->obj = ro;
  *(jc_mref_state **)((char *)(intptr_t)ro + 8) = rs;
  return jc_optional_of(ro);
}

int64_t jc_mf_findAll(int64_t mf) {
  if (mf == 0) jc_throw_null();
  jc_finder_state *st = *(jc_finder_state **)((char *)(intptr_t)mf + 8);
  int64_t set = jm_set_new();
  if (st == NULL) return set;
  for (int32_t i = 0; i < st->count; i++) {
    jc_mref_state *rs = (jc_mref_state *)GC_MALLOC(sizeof(jc_mref_state));
    rs->meta = st->mods[i];
    int64_t ro = jm_obj_new("java/lang/module/ModuleReference");
    rs->obj = ro;
    *(jc_mref_state **)((char *)(intptr_t)ro + 8) = rs;
    jc_set_add(set, ro);
  }
  return set;
}

/* --------------------------------------------- provider discovery hook */

void jc_module_service_providers(int64_t iface, int64_t list, int64_t layerObj) {
  if (iface == 0 || list == 0) return;
  jc_class *k = (jc_class *)(intptr_t)iface;
  if (k->name == NULL) return;
  const char *service = jm_internal_to_dotted(k->name);
  int32_t layer_id = -1;
  if (layerObj != 0) {
    jc_layer_state *ls = jm_layer_of(layerObj);
    if (ls != NULL) layer_id = ls->id;
  }
  for (int32_t i = 0; i < g_module_count; i++) {
    jc_module_meta *m = &g_modules[i];
    if (layer_id >= 0 && layerObj != 0) {
      int32_t in = 0;
      int64_t stack[256];
      int32_t sp = 0;
      stack[sp++] = layerObj;
      while (sp > 0 && !in) {
        jc_layer_state *ls = jm_layer_of(stack[--sp]);
        for (int32_t j = 0; j < ls->module_count; j++) if (ls->modules[j] == i) in = 1;
        if (ls->parents_obj != 0) {
          int64_t pit = jc_coll_iterator(ls->parents_obj);
          while (pit != 0 && jc_iter_hasNext(pit) && sp < 256) stack[sp++] = jc_iter_next(pit);
        }
      }
      if (!in) continue;
    }
    for (int32_t p = 0; p < m->provide_count; p++) {
      if (!jm_str_eq(m->provides[p].service, service)) continue;
      for (int32_t pi = 0; pi < m->provides[p].provider_count; pi++) {
        const char *dotted = m->provides[p].providers[pi];
        char *internal = jm_dotted_to_internal(dotted);
        jc_class *impl = jc_class_for_name(internal);
        if (impl == NULL) continue;
        int64_t already = 0;
        int32_t n = jc_list_size(list);
        for (int32_t x = 0; x < n; x++) {
          int64_t item = jc_list_get(list, x);
          if (item != 0 && (int64_t)(intptr_t)jc_class_of(item) == (int64_t)(intptr_t)impl) {
            already = 1;
            break;
          }
        }
        if (already) continue;
        int64_t obj = jc_reflect_class_newInstance((int64_t)(intptr_t)impl);
        jc_list_add(list, obj);
      }
    }
  }
}

/* Compatibility entry points for the basic module API used by the
 * class-loading runtime and tests. */
int32_t jc_module_isUnnamed(int64_t o) { return !jc_module_isNamed(o); }

int64_t jc_classloader_getUnnamedModule(int64_t loader) {
  if (loader == 0) jc_throw_null();
  return jm_unnamed_module_obj(loader);
}

int64_t jc_module_finder_of_strings(int64_t paths) { return jc_mf_of(paths); }

int64_t jc_module_descriptor_toString(int64_t obj) { return jc_md_toString(obj); }

int64_t jc_module_layer_toString(int64_t layer) { return jc_layer_toString(layer); }
