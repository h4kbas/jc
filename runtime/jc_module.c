/* Basic JPMS module descriptors, finders, configurations and module layers. */
#include "jc.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct module_ref_state {
  char *name;
  char *location;
  char *main_class;
  char **packages;
  int32_t pkg_count;
  char **requires;
  int32_t req_count;
  int64_t ref_obj;
  int64_t desc_obj;
  int32_t boot;
  struct module_ref_state *next;
} module_ref_state;

typedef struct finder_state {
  char **paths;
  int32_t path_count;
  module_ref_state *refs;
  int32_t built;
  int32_t system;
  int64_t obj;
  struct finder_state *next;
} finder_state;

typedef struct config_state {
  module_ref_state **refs;
  int32_t count;
  int64_t obj;
  struct config_state *next;
} config_state;

typedef struct module_state {
  char *name;
  int64_t loader;
  int64_t layer;
  module_ref_state *ref;
  int64_t obj;
  struct module_state *next;
} module_state;

typedef struct layer_state {
  int64_t obj;
  config_state *config;
  module_state **modules;
  int32_t module_count;
  int64_t *parents;
  int32_t parent_count;
  struct layer_state *next;
} layer_state;

typedef struct package_binding {
  int64_t loader;
  char *package;
  int64_t module_obj;
  struct package_binding *next;
} package_binding;

static finder_state *g_finders;
static config_state *g_configs;
static module_state *g_modules;
static layer_state *g_layers;
static package_binding *g_pkg_bindings;
static int64_t g_boot_layer;
static int64_t g_empty_layer;
static int64_t g_boot_java_base;

static char *mod_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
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
  out[n] = 0;
  return out;
}

static char *mod_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *o = (char *)GC_MALLOC(n + 1);
  memcpy(o, s, n + 1);
  return o;
}

static int64_t mod_jstr(const char *s) {
  if (s == NULL) return 0;
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static void mod_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static char *dotted_package(const char *s) {
  char *o = mod_strdup(s != NULL ? s : "");
  for (char *p = o; *p; p++) if (*p == '/') *p = '.';
  return o;
}

/* ------------------------------------------------------- classfile parser */

typedef struct cp_entry {
  const uint8_t *data;
  int32_t len;
  int32_t tag;
  uint16_t ref1;
  uint16_t ref2;
} cp_entry;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t rd32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t cp_utf8_index(const cp_entry *cp, int32_t cp_count, int32_t idx) {
  if (idx <= 0 || idx >= cp_count) return 0;
  if (cp[idx].tag == 19 || cp[idx].tag == 20 || cp[idx].tag == 7 || cp[idx].tag == 8)
    return cp[idx].ref1;
  return 0;
}

static module_ref_state *parse_module_info(const uint8_t *b, int32_t len, const char *location) {
  if (len < 10 || b[0] != 0xCA || b[1] != 0xFE || b[2] != 0xBA || b[3] != 0xBE) return NULL;
  int32_t pos = 8;
  int32_t cp_count = rd16(b + pos); pos += 2;
  if (cp_count <= 0) return NULL;
  cp_entry *cp = (cp_entry *)GC_MALLOC(sizeof(cp_entry) * (size_t)cp_count);
  memset(cp, 0, sizeof(cp_entry) * (size_t)cp_count);
  for (int32_t i = 1; i < cp_count; i++) {
    if (pos >= len) return NULL;
    uint8_t tag = b[pos++];
    cp[i].tag = tag;
    switch (tag) {
      case 1: {
        if (pos + 2 > len) return NULL;
        int32_t l = rd16(b + pos); pos += 2;
        if (pos + l > len) return NULL;
        cp[i].data = b + pos; cp[i].len = l; pos += l;
        break;
      }
      case 3: case 4: pos += 4; break;
      case 5: case 6: pos += 8; i++; break;
      case 7: case 8: case 16: case 19: case 20:
        if (pos + 2 > len) return NULL;
        cp[i].ref1 = rd16(b + pos); pos += 2; break;
      case 9: case 10: case 11: case 12: case 17: case 18:
        if (pos + 4 > len) return NULL;
        cp[i].ref1 = rd16(b + pos);
        cp[i].ref2 = rd16(b + pos + 2);
        pos += 4; break;
      case 15: pos += 3; break;
      default: return NULL;
    }
  }
  if (pos + 8 > len) return NULL;
  pos += 6; /* access, this, super */
  int32_t ic = rd16(b + pos); pos += 2 + ic * 2;
  if (pos + 2 > len) return NULL;
  int32_t fc = rd16(b + pos); pos += 2;
  for (int32_t i = 0; i < fc; i++) {
    if (pos + 6 > len) return NULL;
    pos += 6;
    int32_t ac = rd16(b + pos); pos += 2;
    for (int32_t a = 0; a < ac; a++) {
      if (pos + 6 > len) return NULL;
      pos += 2;
      uint32_t al = rd32(b + pos); pos += 4;
      if (al > (uint32_t)(len - pos)) return NULL;
      pos += (int32_t)al;
    }
  }
  if (pos + 2 > len) return NULL;
  int32_t mc = rd16(b + pos); pos += 2;
  for (int32_t i = 0; i < mc; i++) {
    if (pos + 6 > len) return NULL;
    pos += 6;
    int32_t ac = rd16(b + pos); pos += 2;
    for (int32_t a = 0; a < ac; a++) {
      if (pos + 6 > len) return NULL;
      pos += 2;
      uint32_t al = rd32(b + pos); pos += 4;
      if (al > (uint32_t)(len - pos)) return NULL;
      pos += (int32_t)al;
    }
  }
  if (pos + 2 > len) return NULL;
  int32_t attr_count = rd16(b + pos); pos += 2;
  module_ref_state *ref = (module_ref_state *)GC_MALLOC(sizeof(module_ref_state));
  memset(ref, 0, sizeof *ref);
  ref->location = mod_strdup(location);
  char **pkgs = NULL; int32_t pkg_count = 0, pkg_cap = 0;
  char **reqs = NULL; int32_t req_count = 0, req_cap = 0;
  for (int32_t a = 0; a < attr_count; a++) {
    if (pos + 6 > len) break;
    int32_t an = rd16(b + pos); pos += 2;
    uint32_t al = rd32(b + pos); pos += 4;
    if (al > (uint32_t)(len - pos)) break;
    const uint8_t *ap = b + pos;
    int32_t al_i = (int32_t)al;
    if (an > 0 && an < cp_count && cp[an].tag == 1) {
      const char *aname = (const char *)cp[an].data;
      int32_t anlen = cp[an].len;
      if (anlen == 6 && memcmp(aname, "Module", 6) == 0) {
        int32_t q = 0;
        if (q + 8 <= al_i) {
          int32_t mod_idx = rd16(ap + q); q += 2;
          q += 2;
          q += 2;
          int32_t ni = cp_utf8_index(cp, cp_count, mod_idx);
          if (ni > 0 && ni < cp_count && cp[ni].tag == 1) {
            char *nm = (char *)GC_MALLOC((size_t)cp[ni].len + 1);
            memcpy(nm, cp[ni].data, (size_t)cp[ni].len); nm[cp[ni].len] = 0;
            ref->name = nm;
          }
          int32_t rc = (q + 2 <= al_i) ? rd16(ap + q) : 0; q += 2;
          for (int32_t i = 0; i < rc && q + 6 <= al_i; i++) {
            int32_t rn = rd16(ap + q); q += 6;
            int32_t ri = cp_utf8_index(cp, cp_count, rn);
            if (ri > 0 && ri < cp_count && cp[ri].tag == 1) {
              if (req_count == req_cap) {
                req_cap = req_cap ? req_cap * 2 : 4;
                char **g = (char **)GC_MALLOC(sizeof(char *) * (size_t)req_cap);
                if (req_count) memcpy(g, reqs, sizeof(char *) * (size_t)req_count);
                reqs = g;
              }
              char *nm = (char *)GC_MALLOC((size_t)cp[ri].len + 1);
              memcpy(nm, cp[ri].data, (size_t)cp[ri].len); nm[cp[ri].len] = 0;
              reqs[req_count++] = nm;
            }
          }
        }
      } else if (anlen == 14 && memcmp(aname, "ModulePackages", 14) == 0) {
        if (al_i >= 2) {
          int32_t pc = rd16(ap);
          int32_t q = 2;
          for (int32_t i = 0; i < pc && q + 2 <= al_i; i++) {
            int32_t pi = rd16(ap + q); q += 2;
            int32_t ni = cp_utf8_index(cp, cp_count, pi);
            if (ni > 0 && ni < cp_count && cp[ni].tag == 1) {
              if (pkg_count == pkg_cap) {
                pkg_cap = pkg_cap ? pkg_cap * 2 : 4;
                char **g = (char **)GC_MALLOC(sizeof(char *) * (size_t)pkg_cap);
                if (pkg_count) memcpy(g, pkgs, sizeof(char *) * (size_t)pkg_count);
                pkgs = g;
              }
              char *raw = (char *)GC_MALLOC((size_t)cp[ni].len + 1);
              memcpy(raw, cp[ni].data, (size_t)cp[ni].len); raw[cp[ni].len] = 0;
              pkgs[pkg_count++] = dotted_package(raw);
            }
          }
        }
      } else if (anlen == 15 && memcmp(aname, "ModuleMainClass", 15) == 0) {
        if (al_i >= 2) {
          int32_t ci = rd16(ap);
          int32_t ni = cp_utf8_index(cp, cp_count, ci);
          if (ni > 0 && ni < cp_count && cp[ni].tag == 1) {
            char *raw = (char *)GC_MALLOC((size_t)cp[ni].len + 1);
            memcpy(raw, cp[ni].data, (size_t)cp[ni].len); raw[cp[ni].len] = 0;
            ref->main_class = dotted_package(raw);
          }
        }
      }
    }
    pos += al_i;
  }
  ref->packages = pkgs;
  ref->pkg_count = pkg_count;
  ref->requires = reqs;
  ref->req_count = req_count;
  if (ref->name == NULL) return NULL;
  return ref;
}

static module_ref_state *read_module_ref(const char *location) {
  if (location == NULL) return NULL;
  struct stat st;
  if (stat(location, &st) != 0) return NULL;
  if (S_ISDIR(st.st_mode)) {
    size_t n = strlen(location) + 20;
    char *path = (char *)GC_MALLOC(n);
    snprintf(path, n, "%s/module-info.class", location);
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (buf == NULL) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if ((long)got != sz) { free(buf); return NULL; }
    module_ref_state *ref = parse_module_info(buf, (int32_t)sz, location);
    free(buf);
    return ref;
  }
  if (S_ISREG(st.st_mode)) {
    int64_t bytes = jc_zip_read_entry_bytes(mod_jstr(location), mod_jstr("module-info.class"));
    if (bytes == 0) return NULL;
    jc_array *arr = (jc_array *)(intptr_t)bytes;
    return parse_module_info((const uint8_t *)arr->data, arr->length, location);
  }
  return NULL;
}

/* ------------------------------------------------------------- finder */

static int path_is_dir_mod(const char *p) {
  struct stat st;
  return p != NULL && stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static char *path_join(const char *a, const char *b) {
  size_t n = strlen(a) + strlen(b) + 2;
  char *o = (char *)GC_MALLOC(n);
  if (a[0] && a[strlen(a) - 1] == '/') snprintf(o, n, "%s%s", a, b);
  else snprintf(o, n, "%s/%s", a, b);
  return o;
}

static module_ref_state *synthetic_ref(const char *name, const char *const *pkgs,
                                       int32_t pkg_count, int32_t boot);

static void finder_add_ref(finder_state *fs, module_ref_state *ref) {
  if (ref == NULL) return;
  for (module_ref_state *r = fs->refs; r != NULL; r = r->next) {
    if (r->name != NULL && ref->name != NULL && strcmp(r->name, ref->name) == 0) return;
  }
  ref->next = fs->refs;
  fs->refs = ref;
}

static void finder_scan(finder_state *fs) {
  if (fs->built) return;
  fs->built = 1;
  if (fs->system) {
    static const char *base_pkgs[] = {"java.lang", "java.util"};
    finder_add_ref(fs, synthetic_ref("java.base", base_pkgs, 2, 1));
  }
  for (int32_t i = 0; i < fs->path_count; i++) {
    const char *p = fs->paths[i];
    if (path_is_dir_mod(p)) {
      module_ref_state *direct = read_module_ref(p);
      if (direct != NULL) {
        finder_add_ref(fs, direct);
        continue;
      }
      DIR *d = opendir(p);
      if (d == NULL) continue;
      struct dirent *e;
      while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char *child = path_join(p, e->d_name);
        module_ref_state *ref = read_module_ref(child);
        if (ref != NULL) finder_add_ref(fs, ref);
      }
      closedir(d);
    } else {
      module_ref_state *ref = read_module_ref(p);
      if (ref != NULL) finder_add_ref(fs, ref);
    }
  }
}

static finder_state *finder_of(int64_t obj) {
  for (finder_state *fs = g_finders; fs != NULL; fs = fs->next) {
    if (fs->obj == obj) return fs;
  }
  return NULL;
}

static finder_state *new_finder(void) {
  jc_class *k = jc_class_for_name("java/lang/module/ModuleFinder");
  if (k == NULL) return NULL;
  jc_object *o = (jc_object *)jc_alloc(k);
  finder_state *fs = (finder_state *)GC_MALLOC(sizeof(finder_state));
  memset(fs, 0, sizeof *fs);
  fs->obj = (int64_t)(intptr_t)o;
  *(finder_state **)((char *)o + 8) = fs;
  fs->next = g_finders;
  g_finders = fs;
  return fs;
}

static int64_t finder_of_array(int64_t paths, int32_t from_strings) {
  finder_state *fs = new_finder();
  if (fs == NULL) return 0;
  if (paths != 0) {
    jc_array *a = (jc_array *)(intptr_t)paths;
    fs->path_count = a->length;
    fs->paths = (char **)GC_MALLOC(sizeof(char *) * (size_t)(a->length > 0 ? a->length : 1));
    for (int32_t i = 0; i < a->length; i++) {
      int64_t item = ((int64_t *)a->data)[i];
      if (!from_strings) {
        /* java.nio.file.Path -> toString() */
        jc_class *pk = jc_class_of(item);
        void *tofn = pk != NULL ? jc_itab_lookup_opt(pk, jc_class_for_name("java/lang/CharSequence"),
                                                     "toString", "()Ljava/lang/String;") : NULL;
        int64_t s = tofn != NULL ? ((int64_t (*)(int64_t))tofn)(item)
                                 : jc_obj_toString(item);
        fs->paths[i] = mod_utf8(s);
      } else {
        fs->paths[i] = mod_utf8(item);
      }
    }
  }
  return fs->obj;
}

int64_t jc_module_finder_of(int64_t paths) { return finder_of_array(paths, 0); }
int64_t jc_module_finder_of_strings(int64_t paths) { return finder_of_array(paths, 1); }
int64_t jc_module_finder_ofSystem(void) {
  finder_state *fs = new_finder();
  if (fs == NULL) return 0;
  fs->system = 1;
  return fs->obj;
}

/* ----------------------------------------------------- descriptor/ref objs */

static module_ref_state *module_ref_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(module_ref_state **)((char *)(intptr_t)obj + 8);
}

static int64_t module_descriptor_object(module_ref_state *ref) {
  if (ref == NULL) return 0;
  if (ref->desc_obj != 0) return ref->desc_obj;
  jc_class *k = jc_class_for_name("java/lang/module/ModuleDescriptor");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(module_ref_state **)((char *)o + 8) = ref;
  ref->desc_obj = (int64_t)(intptr_t)o;
  return ref->desc_obj;
}

static int64_t module_reference_object(module_ref_state *ref) {
  if (ref == NULL) return 0;
  if (ref->ref_obj != 0) return ref->ref_obj;
  jc_class *k = jc_class_for_name("java/lang/module/ModuleReference");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(module_ref_state **)((char *)o + 8) = ref;
  ref->ref_obj = (int64_t)(intptr_t)o;
  return ref->ref_obj;
}

static int64_t module_descriptor_packages_set(module_ref_state *ref) {
  jc_class *sk = jc_class_for_name("java/util/HashSet");
  if (sk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(sk);
  jc_hashset_init((int64_t)(intptr_t)o);
  if (ref != NULL) {
    for (int32_t i = 0; i < ref->pkg_count; i++)
      jc_set_add((int64_t)(intptr_t)o, mod_jstr(ref->packages[i]));
  }
  return (int64_t)(intptr_t)o;
}

int64_t jc_module_descriptor_name(int64_t obj) {
  module_ref_state *ref = module_ref_of(obj);
  return mod_jstr(ref->name);
}
int64_t jc_module_descriptor_packages(int64_t obj) {
  return module_descriptor_packages_set(module_ref_of(obj));
}
int64_t jc_module_descriptor_empty_set(void) {
  return module_descriptor_packages_set(NULL);
}
int64_t jc_module_descriptor_empty_optional(void) {
  return jc_optional_empty();
}
int64_t jc_module_descriptor_mainClass(int64_t obj) {
  module_ref_state *ref = module_ref_of(obj);
  if (ref->main_class == NULL) return jc_optional_empty();
  return jc_optional_of(mod_jstr(ref->main_class));
}
int64_t jc_module_descriptor_toString(int64_t obj) {
  module_ref_state *ref = module_ref_of(obj);
  return mod_jstr(ref->name);
}
int32_t jc_module_descriptor_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  module_ref_state *ra = module_ref_of(a);
  module_ref_state *rb = module_ref_of(b);
  return strcmp(ra->name, rb->name) == 0;
}
int32_t jc_module_descriptor_hashCode(int64_t obj) {
  module_ref_state *ref = module_ref_of(obj);
  int32_t h = 0;
  for (const char *p = ref->name; p && *p; p++) h = h * 31 + (unsigned char)*p;
  return h;
}

int64_t jc_module_reference_descriptor(int64_t obj) {
  return module_descriptor_object(module_ref_of(obj));
}
int64_t jc_module_reference_location(int64_t obj) {
  (void)obj;
  return jc_optional_empty();
}
int64_t jc_module_finder_find(int64_t finder, int64_t name) {
  finder_state *fs = finder_of(finder);
  if (fs == NULL) return jc_optional_empty();
  finder_scan(fs);
  char *want = mod_utf8(name);
  for (module_ref_state *r = fs->refs; r != NULL; r = r->next) {
    if (r->name != NULL && strcmp(r->name, want) == 0)
      return jc_optional_of(module_reference_object(r));
  }
  return jc_optional_empty();
}
int64_t jc_module_finder_findAll(int64_t finder) {
  finder_state *fs = finder_of(finder);
  jc_class *sk = jc_class_for_name("java/util/HashSet");
  if (sk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(sk);
  jc_hashset_init((int64_t)(intptr_t)o);
  if (fs != NULL) {
    finder_scan(fs);
    for (module_ref_state *r = fs->refs; r != NULL; r = r->next) {
      int64_t ro = module_reference_object(r);
      if (ro != 0) jc_set_add((int64_t)(intptr_t)o, ro);
    }
  }
  return (int64_t)(intptr_t)o;
}

/* ------------------------------------------------------ configuration */

static config_state *config_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(config_state **)((char *)(intptr_t)obj + 8);
}

static int64_t new_config(module_ref_state **refs, int32_t count) {
  jc_class *k = jc_class_for_name("java/lang/module/Configuration");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  config_state *cs = (config_state *)GC_MALLOC(sizeof(config_state));
  memset(cs, 0, sizeof *cs);
  cs->refs = refs;
  cs->count = count;
  cs->obj = (int64_t)(intptr_t)o;
  *(config_state **)((char *)o + 8) = cs;
  cs->next = g_configs;
  g_configs = cs;
  return cs->obj;
}

static int ref_name_in(module_ref_state **refs, int32_t count, const char *name) {
  for (int32_t i = 0; i < count; i++)
    if (refs[i] != NULL && strcmp(refs[i]->name, name) == 0) return 1;
  return 0;
}

static int64_t iter_collection_collect(int64_t coll, int64_t **out_items, int32_t *out_count) {
  *out_items = NULL;
  *out_count = 0;
  if (coll == 0) return 0;
  jc_class *ck = jc_class_of(coll);
  if (ck == NULL) return 0;
  int64_t it = 0;
  jc_class *setk = jc_class_for_name("java/util/Set");
  jc_class *listk = jc_class_for_name("java/util/List");
  if (setk != NULL && jc_instanceof(coll, setk)) {
    it = jc_set_iterator(coll);
  } else if (listk != NULL && jc_instanceof(coll, listk)) {
    it = jc_list_iterator(coll);
  } else {
    void *iterfn = jc_itab_lookup_opt(ck, jc_class_for_name("java/lang/Iterable"),
                                      "iterator", "()Ljava/util/Iterator;");
    if (iterfn == NULL) return 0;
    it = ((int64_t (*)(int64_t))iterfn)(coll);
  }
  while (it != 0) {
    jc_class *ik = jc_class_of(it);
    void *has = jc_itab_lookup_opt(ik, jc_class_for_name("java/util/Iterator"), "hasNext", "()Z");
    void *next = jc_itab_lookup_opt(ik, jc_class_for_name("java/util/Iterator"),
                                    "next", "()Ljava/lang/Object;");
    if (has == NULL || next == NULL) break;
    if (!((int32_t (*)(int64_t))has)(it)) break;
    int64_t item = ((int64_t (*)(int64_t))next)(it);
    int64_t *g = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(*out_count + 1));
    if (*out_count) memcpy(g, *out_items, sizeof(int64_t) * (size_t)*out_count);
    g[*out_count] = item;
    *out_items = g;
    (*out_count)++;
  }
  return 1;
}

static int64_t config_resolve_impl(int64_t before, int64_t after, int64_t roots) {
  module_ref_state **found = NULL;
  int32_t found_count = 0, found_cap = 0;
  int64_t finders[2] = {before, after};
  for (int fi = 0; fi < 2; fi++) {
    finder_state *fs = finder_of(finders[fi]);
    if (fs == NULL) continue;
    finder_scan(fs);
    for (module_ref_state *r = fs->refs; r != NULL; r = r->next) {
      if (ref_name_in(found, found_count, r->name)) continue;
      if (found_count == found_cap) {
        found_cap = found_cap ? found_cap * 2 : 8;
        module_ref_state **g = (module_ref_state **)GC_MALLOC(sizeof(module_ref_state *) * (size_t)found_cap);
        if (found_count) memcpy(g, found, sizeof(module_ref_state *) * (size_t)found_count);
        found = g;
      }
      found[found_count++] = r;
    }
  }
  module_ref_state **selected = NULL;
  int32_t sel_count = 0, sel_cap = 0;
  int64_t *root_items = NULL;
  int32_t root_count = 0;
  iter_collection_collect(roots, &root_items, &root_count);
  for (int32_t i = 0; i < root_count; i++) {
    char *nm = mod_utf8(root_items[i]);
    if (ref_name_in(selected, sel_count, nm)) continue;
    for (int32_t j = 0; j < found_count; j++) {
      if (strcmp(found[j]->name, nm) == 0) {
        if (sel_count == sel_cap) {
          sel_cap = sel_cap ? sel_cap * 2 : 8;
          module_ref_state **g = (module_ref_state **)GC_MALLOC(sizeof(module_ref_state *) * (size_t)sel_cap);
          if (sel_count) memcpy(g, selected, sizeof(module_ref_state *) * (size_t)sel_count);
          selected = g;
        }
        selected[sel_count++] = found[j];
        break;
      }
    }
  }
  int32_t changed = 1;
  while (changed) {
    changed = 0;
    int32_t base = sel_count;
    for (int32_t i = 0; i < base; i++) {
      module_ref_state *r = selected[i];
      for (int32_t j = 0; j < r->req_count; j++) {
        const char *req = r->requires[j];
        if (strcmp(req, "java.base") == 0 || ref_name_in(selected, sel_count, req)) continue;
        for (int32_t k = 0; k < found_count; k++) {
          if (strcmp(found[k]->name, req) == 0) {
            if (sel_count == sel_cap) {
              sel_cap = sel_cap ? sel_cap * 2 : 8;
              module_ref_state **g = (module_ref_state **)GC_MALLOC(sizeof(module_ref_state *) * (size_t)sel_cap);
              if (sel_count) memcpy(g, selected, sizeof(module_ref_state *) * (size_t)sel_count);
              selected = g;
            }
            selected[sel_count++] = found[k];
            changed = 1;
            break;
          }
        }
      }
    }
  }
  return new_config(selected, sel_count);
}

int64_t jc_configuration_empty(void) { return new_config(NULL, 0); }
int64_t jc_configuration_resolve(int64_t before, int64_t parents, int64_t after, int64_t roots) {
  (void)parents;
  return config_resolve_impl(before, after, roots);
}
int64_t jc_configuration_resolve_inst(int64_t self, int64_t before, int64_t after, int64_t roots) {
  (void)self;
  return config_resolve_impl(before, after, roots);
}
int64_t jc_configuration_resolveAndBind(int64_t before, int64_t parents, int64_t after, int64_t roots) {
  (void)parents;
  return config_resolve_impl(before, after, roots);
}
int64_t jc_configuration_resolveAndBind_inst(int64_t self, int64_t before, int64_t after, int64_t roots) {
  (void)self;
  return config_resolve_impl(before, after, roots);
}
int64_t jc_configuration_parents(int64_t obj) {
  (void)obj;
  jc_class *lk = jc_class_for_name("java/util/ArrayList");
  if (lk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(lk);
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}
int64_t jc_configuration_modules(int64_t obj) {
  config_state *cs = config_of(obj);
  jc_class *sk = jc_class_for_name("java/util/HashSet");
  if (sk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(sk);
  jc_hashset_init((int64_t)(intptr_t)o);
  jc_class *rk = jc_class_for_name("java/lang/module/ResolvedModule");
  for (int32_t i = 0; i < cs->count && rk != NULL; i++) {
    jc_object *ro = (jc_object *)jc_alloc(rk);
    *(module_ref_state **)((char *)ro + 8) = cs->refs[i];
    jc_set_add((int64_t)(intptr_t)o, (int64_t)(intptr_t)ro);
  }
  return (int64_t)(intptr_t)o;
}
int64_t jc_configuration_findModule(int64_t obj, int64_t name) {
  config_state *cs = config_of(obj);
  char *want = mod_utf8(name);
  for (int32_t i = 0; i < cs->count; i++) {
    if (strcmp(cs->refs[i]->name, want) == 0) {
      jc_class *rk = jc_class_for_name("java/lang/module/ResolvedModule");
      if (rk == NULL) break;
      jc_object *ro = (jc_object *)jc_alloc(rk);
      *(module_ref_state **)((char *)ro + 8) = cs->refs[i];
      return jc_optional_of((int64_t)(intptr_t)ro);
    }
  }
  return jc_optional_empty();
}

int64_t jc_resolved_module_name(int64_t obj) {
  module_ref_state *ref = *(module_ref_state **)((char *)(intptr_t)obj + 8);
  return mod_jstr(ref->name);
}
int64_t jc_resolved_module_reference(int64_t obj) {
  module_ref_state *ref = *(module_ref_state **)((char *)(intptr_t)obj + 8);
  return module_reference_object(ref);
}
int64_t jc_resolved_module_toString(int64_t obj) {
  module_ref_state *ref = *(module_ref_state **)((char *)(intptr_t)obj + 8);
  return mod_jstr(ref->name);
}
int32_t jc_resolved_module_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  module_ref_state *ra = *(module_ref_state **)((char *)(intptr_t)a + 8);
  module_ref_state *rb = *(module_ref_state **)((char *)(intptr_t)b + 8);
  return strcmp(ra->name, rb->name) == 0;
}
int32_t jc_resolved_module_hashCode(int64_t obj) {
  module_ref_state *ref = *(module_ref_state **)((char *)(intptr_t)obj + 8);
  int32_t h = 0;
  for (const char *p = ref->name; p && *p; p++) h = h * 31 + (unsigned char)*p;
  return h;
}

/* ---------------------------------------------------------- layers/modules */

static module_state *module_state_for_obj(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(module_state **)((char *)(intptr_t)obj + 8);
}

static int64_t new_unnamed_module(int64_t loader) {
  jc_class *k = jc_class_for_name("java/lang/Module");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  module_state *ms = (module_state *)GC_MALLOC(sizeof(module_state));
  memset(ms, 0, sizeof *ms);
  ms->name = NULL;
  ms->loader = loader;
  ms->layer = 0;
  ms->obj = (int64_t)(intptr_t)o;
  *(module_state **)((char *)o + 8) = ms;
  ms->next = g_modules;
  g_modules = ms;
  return ms->obj;
}

static int64_t new_named_module(module_ref_state *ref, int64_t loader, int64_t layer) {
  jc_class *k = jc_class_for_name("java/lang/Module");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  module_state *ms = (module_state *)GC_MALLOC(sizeof(module_state));
  memset(ms, 0, sizeof *ms);
  ms->name = ref != NULL ? ref->name : NULL;
  ms->loader = loader;
  ms->layer = layer;
  ms->ref = ref;
  ms->obj = (int64_t)(intptr_t)o;
  *(module_state **)((char *)o + 8) = ms;
  ms->next = g_modules;
  g_modules = ms;
  return ms->obj;
}

static void bind_package_module(int64_t loader, const char *pkg, int64_t module_obj) {
  if (pkg == NULL || module_obj == 0) return;
  package_binding *b = (package_binding *)GC_MALLOC(sizeof(package_binding));
  b->loader = loader;
  b->package = mod_strdup(pkg);
  b->module_obj = module_obj;
  b->next = g_pkg_bindings;
  g_pkg_bindings = b;
}

static int64_t package_module_for(int64_t loader, const char *pkg) {
  for (package_binding *b = g_pkg_bindings; b != NULL; b = b->next) {
    if (b->loader == loader && strcmp(b->package, pkg) == 0) return b->module_obj;
  }
  return 0;
}

static int64_t url_for_path(const char *path) {
  jc_class *k = jc_class_for_name("java/net/URL");
  if (k == NULL) return 0;
  size_t n = strlen(path) + 8;
  char *spec = (char *)GC_MALLOC(n);
  snprintf(spec, n, "file:%s", path);
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_url_init((int64_t)(intptr_t)o, mod_jstr(spec));
  return (int64_t)(intptr_t)o;
}

static int64_t new_url_loader_for_refs(config_state *cs, int32_t single_index, int64_t parent) {
  jc_class *arrk = jc_class_for_name("[Ljava/net/URL;");
  if (arrk == NULL) return 0;
  int32_t count = single_index >= 0 ? 1 : cs->count;
  jc_array *urls = (jc_array *)jc_newarray(arrk, count, 8);
  int32_t n = 0;
  for (int32_t i = 0; i < cs->count; i++) {
    if (single_index >= 0 && i != single_index) continue;
    module_ref_state *r = cs->refs[i];
    if (r->location != NULL) ((int64_t *)urls->data)[n++] = url_for_path(r->location);
  }
  if (n == 0) return parent != 0 ? parent : jc_classloader_getSystem();
  int64_t actual_parent = parent != 0 ? parent : jc_classloader_getSystem();
  int64_t loader = jc_urlclassloader_newInstance_parent((int64_t)(intptr_t)urls, actual_parent);
  jc_classloader_set_module_loader(loader);
  return loader;
}

static int64_t new_layer(config_state *cs, int64_t *parents, int32_t parent_count) {
  jc_class *k = jc_class_for_name("java/lang/ModuleLayer");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  layer_state *ls = (layer_state *)GC_MALLOC(sizeof(layer_state));
  memset(ls, 0, sizeof *ls);
  ls->obj = (int64_t)(intptr_t)o;
  ls->config = cs;
  ls->parents = parents;
  ls->parent_count = parent_count;
  *(layer_state **)((char *)o + 8) = ls;
  ls->next = g_layers;
  g_layers = ls;
  return ls->obj;
}

static layer_state *layer_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(layer_state **)((char *)(intptr_t)obj + 8);
}

static int64_t layer_define(int64_t config, int64_t parent_layers, int64_t parent_loader, int32_t many) {
  config_state *cs = config_of(config);
  int64_t *parents = NULL;
  int32_t parent_count = 0;
  if (parent_layers != 0) {
    int64_t *items = NULL;
    int32_t n = 0;
    iter_collection_collect(parent_layers, &items, &n);
    parents = items;
    parent_count = n;
  }
  int64_t layer = new_layer(cs, parents, parent_count);
  layer_state *ls = layer_of(layer);
  ls->module_count = cs->count;
  ls->modules = (module_state **)GC_MALLOC(sizeof(module_state *) * (size_t)(cs->count > 0 ? cs->count : 1));
  int64_t shared_loader = many ? 0 : new_url_loader_for_refs(cs, -1, parent_loader);
  for (int32_t i = 0; i < cs->count; i++) {
    module_ref_state *ref = cs->refs[i];
    int64_t loader = many ? new_url_loader_for_refs(cs, i, parent_loader) : shared_loader;
    int64_t mod = new_named_module(ref, loader, layer);
    ls->modules[i] = module_state_for_obj(mod);
    for (int32_t p = 0; p < ref->pkg_count; p++) {
      bind_package_module(loader, ref->packages[p], mod);
    }
  }
  return layer;
}

static module_ref_state *synthetic_ref(const char *name, const char *const *pkgs,
                                       int32_t pkg_count, int32_t boot) {
  module_ref_state *r = (module_ref_state *)GC_MALLOC(sizeof(module_ref_state));
  memset(r, 0, sizeof *r);
  r->name = mod_strdup(name);
  r->boot = boot;
  r->pkg_count = pkg_count;
  r->packages = (char **)GC_MALLOC(sizeof(char *) * (size_t)(pkg_count > 0 ? pkg_count : 1));
  for (int32_t i = 0; i < pkg_count; i++) r->packages[i] = mod_strdup(pkgs[i]);
  return r;
}

int64_t jc_module_layer_empty(void) {
  if (g_empty_layer != 0) return g_empty_layer;
  int64_t cfg = jc_configuration_empty();
  g_empty_layer = new_layer(config_of(cfg), NULL, 0);
  return g_empty_layer;
}

int64_t jc_module_layer_boot(void) {
  if (g_boot_layer != 0) return g_boot_layer;
  static const char *base_pkgs[] = {
    "java.lang","java.lang.reflect","java.lang.invoke","java.lang.annotation","java.lang.ref",
    "java.io","java.util","java.util.concurrent","java.util.concurrent.atomic","java.util.concurrent.locks",
    "java.util.function","java.util.stream","java.util.regex","java.util.jar","java.util.zip",
    "java.util.logging","java.text","java.time","java.time.format","java.time.temporal","java.math",
    "java.net","java.net.http","java.nio","java.nio.charset","java.nio.file","java.nio.file.attribute",
    "java.security","java.security.cert","java.security.spec","javax.crypto","javax.net","javax.net.ssl",
    "javax.security.auth.x500","sun.misc","jdk.internal.misc","jdk.internal.reflect"
  };
  module_ref_state *base = synthetic_ref("java.base", base_pkgs,
      (int32_t)(sizeof base_pkgs / sizeof base_pkgs[0]), 1);
  config_state *cs = (config_state *)GC_MALLOC(sizeof(config_state));
  cs->count = 1;
  cs->refs = (module_ref_state **)GC_MALLOC(sizeof(module_ref_state *));
  cs->refs[0] = base;
  jc_class *ck = jc_class_for_name("java/lang/module/Configuration");
  if (ck != NULL) {
    jc_object *co = (jc_object *)jc_alloc(ck);
    *(config_state **)((char *)co + 8) = cs;
    cs->obj = (int64_t)(intptr_t)co;
  }
  int64_t layer = new_layer(cs, NULL, 0);
  g_boot_layer = layer;
  layer_state *ls = layer_of(layer);
  ls->module_count = 1;
  ls->modules = (module_state **)GC_MALLOC(sizeof(module_state *));
  int64_t mod = new_named_module(base, 0, layer);
  ls->modules[0] = module_state_for_obj(mod);
  g_boot_java_base = mod;
  for (int32_t i = 0; i < base->pkg_count; i++) bind_package_module(0, base->packages[i], mod);
  return g_boot_layer;
}

int64_t jc_module_layer_define_one(int64_t config, int64_t parents, int64_t loader) {
  return layer_define(config, parents, loader, 0);
}
int64_t jc_module_layer_define_many(int64_t config, int64_t parents, int64_t loader) {
  return layer_define(config, parents, loader, 1);
}
int64_t jc_module_layer_define_one_inst(int64_t self, int64_t config, int64_t loader) {
  (void)self;
  return layer_define(config, 0, loader, 0);
}
int64_t jc_module_layer_define_many_inst(int64_t self, int64_t config, int64_t loader) {
  (void)self;
  return layer_define(config, 0, loader, 1);
}
int64_t jc_module_layer_controller_new(int64_t layer) {
  jc_class *k = jc_class_for_name("java/lang/ModuleLayer$Controller");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = layer;
  return (int64_t)(intptr_t)o;
}
int64_t jc_module_layer_controller_layer(int64_t ctl) {
  if (ctl == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)ctl + 8);
}
int64_t jc_module_layer_define_one_static(int64_t config, int64_t parents, int64_t loader) {
  return jc_module_layer_controller_new(layer_define(config, parents, loader, 0));
}
int64_t jc_module_layer_define_many_static(int64_t config, int64_t parents, int64_t loader) {
  return jc_module_layer_controller_new(layer_define(config, parents, loader, 1));
}
int64_t jc_module_layer_configuration(int64_t layer) {
  layer_state *ls = layer_of(layer);
  if (ls->config == NULL) return 0;
  if (ls->config->obj == 0) {
    /* boot/empty configs may have been created without an object */
    jc_class *ck = jc_class_for_name("java/lang/module/Configuration");
    if (ck != NULL) {
      jc_object *co = (jc_object *)jc_alloc(ck);
      *(config_state **)((char *)co + 8) = ls->config;
      ls->config->obj = (int64_t)(intptr_t)co;
    }
  }
  return ls->config->obj;
}
int64_t jc_module_layer_parents(int64_t layer) {
  layer_state *ls = layer_of(layer);
  jc_class *lk = jc_class_for_name("java/util/ArrayList");
  if (lk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(lk);
  jc_list_init((int64_t)(intptr_t)o);
  for (int32_t i = 0; i < ls->parent_count; i++) jc_list_add((int64_t)(intptr_t)o, ls->parents[i]);
  return (int64_t)(intptr_t)o;
}
int64_t jc_module_layer_modules(int64_t layer) {
  layer_state *ls = layer_of(layer);
  jc_class *sk = jc_class_for_name("java/util/HashSet");
  if (sk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(sk);
  jc_hashset_init((int64_t)(intptr_t)o);
  for (int32_t i = 0; i < ls->module_count; i++) {
    if (ls->modules[i] != NULL) jc_set_add((int64_t)(intptr_t)o, ls->modules[i]->obj);
  }
  return (int64_t)(intptr_t)o;
}
int64_t jc_module_layer_findModule(int64_t layer, int64_t name) {
  layer_state *ls = layer_of(layer);
  char *want = mod_utf8(name);
  for (int32_t i = 0; i < ls->module_count; i++) {
    module_state *ms = ls->modules[i];
    if (ms != NULL && ms->name != NULL && strcmp(ms->name, want) == 0)
      return jc_optional_of(ms->obj);
  }
  return jc_optional_empty();
}
int64_t jc_module_layer_findLoader(int64_t layer, int64_t name) {
  layer_state *ls = layer_of(layer);
  char *want = mod_utf8(name);
  for (int32_t i = 0; i < ls->module_count; i++) {
    module_state *ms = ls->modules[i];
    if (ms != NULL && ms->name != NULL && strcmp(ms->name, want) == 0) {
      if (ms->loader == 0) mod_throw("java/lang/module/FindException", "module has no loader");
      return ms->loader;
    }
  }
  mod_throw("java/lang/module/FindException", "module not found");
  return 0;
}
int64_t jc_module_layer_toString(int64_t layer) {
  layer_state *ls = layer_of(layer);
  char buf[256];
  snprintf(buf, sizeof buf, "ModuleLayer[%d modules]", ls->module_count);
  return mod_jstr(buf);
}

/* ------------------------------------------------------------- Module API */

int64_t jc_module_getName(int64_t obj) {
  module_state *ms = module_state_for_obj(obj);
  return ms->name != NULL ? mod_jstr(ms->name) : 0;
}
int32_t jc_module_isNamed(int64_t obj) {
  return module_state_for_obj(obj)->name != NULL ? 1 : 0;
}
int32_t jc_module_isUnnamed(int64_t obj) {
  return module_state_for_obj(obj)->name == NULL ? 1 : 0;
}
int64_t jc_module_getClassLoader(int64_t obj) {
  return module_state_for_obj(obj)->loader;
}
int64_t jc_module_getLayer(int64_t obj) {
  return module_state_for_obj(obj)->layer;
}
int64_t jc_module_getDescriptor(int64_t obj) {
  module_state *ms = module_state_for_obj(obj);
  if (ms->ref == NULL) return 0;
  return module_descriptor_object(ms->ref);
}
int64_t jc_module_getPackages(int64_t obj) {
  module_state *ms = module_state_for_obj(obj);
  jc_class *sk = jc_class_for_name("java/util/HashSet");
  if (sk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(sk);
  jc_hashset_init((int64_t)(intptr_t)o);
  if (ms->ref != NULL) {
    for (int32_t i = 0; i < ms->ref->pkg_count; i++)
      jc_set_add((int64_t)(intptr_t)o, mod_jstr(ms->ref->packages[i]));
  }
  return (int64_t)(intptr_t)o;
}
int64_t jc_module_getResourceAsStream(int64_t obj, int64_t name) {
  module_state *ms = module_state_for_obj(obj);
  int64_t loader = ms->loader != 0 ? ms->loader : jc_classloader_getSystem();
  return jc_classloader_v_getResourceAsStream(loader, name);
}
int32_t jc_module_canRead(int64_t obj, int64_t other) { (void)obj; (void)other; return 1; }
int32_t jc_module_isExported(int64_t obj, int64_t pkg, int64_t other) {
  (void)obj; (void)pkg; (void)other; return 1;
}
int32_t jc_module_isExported1(int64_t obj, int64_t pkg) {
  (void)obj; (void)pkg; return 1;
}
int32_t jc_module_isOpen(int64_t obj, int64_t pkg, int64_t other) {
  (void)obj; (void)pkg; (void)other; return 1;
}
int32_t jc_module_isOpen1(int64_t obj, int64_t pkg) {
  (void)obj; (void)pkg; return 1;
}
int64_t jc_module_addReads(int64_t obj, int64_t other) { (void)other; return obj; }
int64_t jc_module_addExports(int64_t obj, int64_t pkg, int64_t other) { (void)pkg; (void)other; return obj; }
int64_t jc_module_addOpens(int64_t obj, int64_t pkg, int64_t other) { (void)pkg; (void)other; return obj; }
int64_t jc_module_toString(int64_t obj) {
  module_state *ms = module_state_for_obj(obj);
  if (ms->name == NULL) return mod_jstr("unnamed module");
  size_t n = strlen(ms->name) + 8;
  char *buf = (char *)GC_MALLOC(n);
  snprintf(buf, n, "module %s", ms->name);
  return mod_jstr(buf);
}

static int64_t unnamed_modules_for_loader(int64_t loader) {
  /* Cache unnamed modules by scanning g_modules. */
  for (module_state *ms = g_modules; ms != NULL; ms = ms->next) {
    if (ms->name == NULL && ms->layer == 0 && ms->loader == loader) return ms->obj;
  }
  return new_unnamed_module(loader);
}

int64_t jc_classloader_getUnnamedModule(int64_t loader) {
  if (loader == 0) jc_throw_null();
  return unnamed_modules_for_loader(loader);
}

static char *class_package_dotted(const char *internal) {
  if (internal == NULL) return mod_strdup("");
  const char *slash = strrchr(internal, '/');
  if (slash == NULL) return mod_strdup("");
  size_t n = (size_t)(slash - internal);
  char *o = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) o[i] = internal[i] == '/' ? '.' : internal[i];
  o[n] = 0;
  return o;
}

int64_t jc_class_getModule(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY && k->component != NULL)
    return jc_class_getModule((int64_t)(intptr_t)k->component);
  char *pkg = class_package_dotted(k->name);
  int64_t loader = jc_class_get_classloader(cls);
  if (loader == 0) {
    int64_t boot = jc_module_layer_boot();
    layer_state *ls = layer_of(boot);
    if (ls->module_count > 0 && ls->modules[0] != NULL) return ls->modules[0]->obj;
    return 0;
  }
  int64_t mod = package_module_for(loader, pkg);
  if (mod != 0) return mod;
  /* Bootstrap/platform classes handled as java.base even when the canonical
     class reports the system loader rather than null. */
  if (k->name != NULL && (strncmp(k->name, "java/", 5) == 0 ||
                          strncmp(k->name, "javax/", 6) == 0 ||
                          strncmp(k->name, "jdk/", 4) == 0 ||
                          strncmp(k->name, "sun/", 4) == 0)) {
    int64_t boot = jc_module_layer_boot();
    layer_state *ls = layer_of(boot);
    if (ls->module_count > 0 && ls->modules[0] != NULL) return ls->modules[0]->obj;
  }
  if (loader == jc_classloader_getSystem()) {
    /* user classpath classes are in the system loader's unnamed module */
    return unnamed_modules_for_loader(loader);
  }
  return unnamed_modules_for_loader(loader);
}
