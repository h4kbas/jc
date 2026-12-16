/* java.lang.ClassLoader hierarchy, URLClassLoader and jar/directory loading. */
#include "jc.h"

#include <ctype.h>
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

typedef struct jc_loader_state {
  int64_t obj;
  int64_t parent;
  int64_t urls; /* java.net.URL[] */
  int32_t kind;
  int32_t closed;
  jc_loaded_entry *loaded;
  struct jc_loader_state *next;
} jc_loader_state;

typedef struct jc_class_binding {
  jc_class *klass;
  int64_t loader;
  struct jc_class_binding *next;
} jc_class_binding;

static jc_loader_state *g_loaders;
static jc_class_binding *g_bindings;
static int64_t g_platform_loader;
static int64_t g_system_loader;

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
  for (jc_loader_state *st = g_loaders; st != NULL; st = st->next) {
    if (st->obj == obj) return st;
  }
  return NULL;
}

static jc_loader_state *new_state(int64_t obj, int32_t kind, int64_t parent) {
  jc_loader_state *st = (jc_loader_state *)GC_MALLOC(sizeof(jc_loader_state));
  memset(st, 0, sizeof *st);
  st->obj = obj;
  st->kind = kind;
  st->parent = parent;
  st->next = g_loaders;
  g_loaders = st;
  return st;
}

static int64_t platform_loader_obj(void) {
  if (g_platform_loader != 0) return g_platform_loader;
  jc_class *k = jc_class_for_name("java/lang/ClassLoader");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  g_platform_loader = (int64_t)(intptr_t)o;
  new_state(g_platform_loader, JC_LOADER_PLATFORM, 0);
  return g_platform_loader;
}

static int64_t system_loader_obj(void) {
  if (g_system_loader != 0) return g_system_loader;
  jc_class *k = jc_class_for_name("java/lang/ClassLoader");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  g_system_loader = (int64_t)(intptr_t)o;
  new_state(g_system_loader, JC_LOADER_SYSTEM, platform_loader_obj());
  return g_system_loader;
}

static jc_loader_state *state_for(int64_t obj, int32_t create) {
  if (obj == 0) jc_throw_null();
  jc_loader_state *st = find_state(obj);
  if (st != NULL) return st;
  if (!create) return NULL;
  int64_t parent = obj == g_system_loader ? 0 : system_loader_obj();
  return new_state(obj, JC_LOADER_DEFAULT, parent);
}

int64_t jc_classloader_getSystem(void) { return system_loader_obj(); }

int64_t jc_classloader_getPlatform(void) { return platform_loader_obj(); }

void jc_classloader_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_loader_state *st = state_for(o, 1);
  st->kind = JC_LOADER_DEFAULT;
  st->parent = system_loader_obj();
}

void jc_classloader_init_parent(int64_t o, int64_t parent) {
  if (o == 0) jc_throw_null();
  jc_loader_state *st = state_for(o, 1);
  st->kind = JC_LOADER_DEFAULT;
  st->parent = parent;
}

void jc_classloader_init_name(int64_t o, int64_t name, int64_t parent) {
  (void)name;
  jc_classloader_init_parent(o, parent);
}

int64_t jc_classloader_getParent(int64_t o) {
  jc_loader_state *st = state_for(o, 1);
  return st->parent;
}

static void urlclass_init_impl(int64_t o, int64_t urls, int64_t parent, int32_t has_parent) {
  if (o == 0) jc_throw_null();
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
  (void)name;
  urlclass_init_impl(o, urls, parent, 1);
}

void jc_urlclassloader_init_name_factory(int64_t o, int64_t name, int64_t urls,
                                         int64_t parent, int64_t factory) {
  (void)name;
  (void)factory;
  urlclass_init_impl(o, urls, parent, 1);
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

/* ------------------------------------------------------- class bindings */

static void bind_class_loader(jc_class *k, int64_t loader) {
  if (k == NULL) return;
  for (jc_class_binding *b = g_bindings; b != NULL; b = b->next) {
    if (b->klass == k) {
      b->loader = loader;
      return;
    }
  }
  jc_class_binding *b = (jc_class_binding *)GC_MALLOC(sizeof(jc_class_binding));
  b->klass = k;
  b->loader = loader;
  b->next = g_bindings;
  g_bindings = b;
}

static int64_t bound_loader(jc_class *k) {
  for (jc_class_binding *b = g_bindings; b != NULL; b = b->next) {
    if (b->klass == k) return b->loader;
  }
  return 0;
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
  int64_t bound = bound_loader(k);
  if (bound != 0) return bound;
  if (is_bootstrap_class(k)) return 0;
  return system_loader_obj();
}

static jc_class *loader_find_loaded(int64_t loader, const char *name) {
  jc_loader_state *st = find_state(loader);
  if (st == NULL) return NULL;
  for (jc_loaded_entry *e = st->loaded; e != NULL; e = e->next) {
    if (e->klass != NULL && e->klass->name != NULL && strcmp(e->klass->name, name) == 0)
      return e->klass;
  }
  return NULL;
}

static void loader_record_loaded(int64_t loader, jc_class *k) {
  if (loader == 0 || k == NULL) return;
  jc_loader_state *st = state_for(loader, 1);
  for (jc_loaded_entry *e = st->loaded; e != NULL; e = e->next) {
    if (e->klass == k) return;
  }
  jc_loaded_entry *e = (jc_loaded_entry *)GC_MALLOC(sizeof(jc_loaded_entry));
  e->klass = k;
  e->next = st->loaded;
  st->loaded = e;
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
  FILE *f = fopen(path, "rb");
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

static int64_t url_find_class(int64_t loader, int64_t nameStr, const char *internal) {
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
      return jc_classloader_defineClass(loader, nameStr, bytes, 0, len);
    }
  }
  return 0;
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

int64_t jc_classloader_loadClass2(int64_t loader, int64_t name, int32_t resolve) {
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
  int64_t r = jc_classloader_v_findClass(loader, name);
  if (r != 0) {
    loader_record_loaded(loader, (jc_class *)(intptr_t)r);
    return r;
  }
  (void)resolve;
  return throw_cnfe(utf8);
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

static int64_t define_impl(int64_t loader, int64_t name, int64_t bytes,
                           int32_t off, int32_t len) {
  if (loader == 0) jc_throw_null();
  jc_class *k = jc_validate_class_bytes(name, bytes, off, len);
  if (k == NULL) return 0;
  if (loader_find_loaded(loader, k->name) != NULL) {
    char msg[600];
    snprintf(msg, sizeof msg, "attempted duplicate class definition for %s", k->name);
    cl_throw("java/lang/LinkageError", msg);
    return 0;
  }
  loader_record_loaded(loader, k);
  bind_class_loader(k, loader);
  return (int64_t)(intptr_t)k;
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
