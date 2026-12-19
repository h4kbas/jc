/* Classpath resources and java.util.ServiceLoader for the closed world. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_resource {
  const char *name;
  const char *data;
  int32_t len;
  const char *url;
} jc_resource;

static const jc_resource *g_res;
static int32_t g_count;

void jc_register_resources(const jc_resource *res, int32_t count) {
  g_res = res;
  g_count = count;
}

const char *jc_find_resource(const char *name, int32_t *len) {
  if (name == NULL) return NULL;
  if (name[0] == '/') name++;
  for (int32_t i = 0; i < g_count; i++) {
    if (strcmp(g_res[i].name, name) == 0) {
      if (len != NULL) *len = g_res[i].len;
      return g_res[i].data;
    }
  }
  const char *builtin = NULL;
  int32_t blen = jc_security_builtin_resource(name, &builtin);
  if (blen >= 0) {
    if (len != NULL) *len = blen;
    return builtin;
  }
  return NULL;
}

static const char *res_basename(const char *name) {
  if (name == NULL) return "";
  const char *slash = strrchr(name, '/');
  return slash != NULL ? slash + 1 : name;
}

static int res_contains_token(const char *name, const char *tok) {
  if (name == NULL || tok == NULL || tok[0] == '\0') return 0;
  size_t tl = strlen(tok);
  for (const char *p = name; *p; p++) {
    size_t i = 0;
    while (i < tl && p[i]) {
      char a = p[i], b = tok[i];
      if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
      if (a != b) break;
      i++;
    }
    if (i == tl) return 1;
  }
  return 0;
}

static int res_host_arch_score(const char *rn) {
#if defined(__aarch64__) || defined(_M_ARM64)
  return res_contains_token(rn, "aarch64") || res_contains_token(rn, "arm64") ||
         res_contains_token(rn, "aarch_64");
#elif defined(__x86_64__) || defined(_M_X64)
  return res_contains_token(rn, "x86_64") || res_contains_token(rn, "x86-64") ||
         res_contains_token(rn, "amd64") || res_contains_token(rn, "x64");
#else
  (void)rn;
  return 0;
#endif
}

static int res_has_foreign_arch(const char *rn) {
#if defined(__aarch64__) || defined(_M_ARM64)
  if (res_contains_token(rn, "aarch64") || res_contains_token(rn, "arm64") ||
      res_contains_token(rn, "aarch_64")) return 0;
  return res_contains_token(rn, "x86_64") || res_contains_token(rn, "x86-64") ||
         res_contains_token(rn, "amd64") || res_contains_token(rn, "x64") ||
         res_contains_token(rn, "ppc64le") || res_contains_token(rn, "s390x") ||
         res_contains_token(rn, "riscv64");
#elif defined(__x86_64__) || defined(_M_X64)
  if (res_contains_token(rn, "x86_64") || res_contains_token(rn, "x86-64") ||
      res_contains_token(rn, "amd64") || res_contains_token(rn, "x64")) return 0;
  return res_contains_token(rn, "aarch64") || res_contains_token(rn, "arm64") ||
         res_contains_token(rn, "aarch_64") || res_contains_token(rn, "ppc64le") ||
         res_contains_token(rn, "s390x") || res_contains_token(rn, "riscv64");
#else
  (void)rn;
  return 0;
#endif
}

const char *jc_find_resource_by_basename(const char *base, int32_t *len, const char **name_out) {
  if (base == NULL) return NULL;
  const char *slash = strrchr(base, '/');
  const char *want = slash != NULL ? slash + 1 : base;
  int best_score = -1;
  int best = -1;
  for (int32_t i = 0; i < g_count; i++) {
    const char *rb = res_basename(g_res[i].name);
    int eq = strcmp(rb, want) == 0;
#ifdef _WIN32
    if (!eq) {
      const char *a = rb, *b = want;
      eq = 1;
      while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) { eq = 0; break; }
        a++; b++;
      }
      if (*a || *b) eq = 0;
    }
#endif
    if (!eq) continue;
    int score = 0;
    const char *rn = g_res[i].name;
    if (res_has_foreign_arch(rn)) continue;
#if defined(_WIN32)
    if (res_contains_token(rn, "win") || res_contains_token(rn, "windows")) score += 4;
#elif defined(__APPLE__)
    if (res_contains_token(rn, "mac") || res_contains_token(rn, "darwin") ||
        res_contains_token(rn, "osx")) score += 4;
#else
    if (res_contains_token(rn, "linux")) score += 4;
#endif
    if (res_host_arch_score(rn)) score += 2;
    if (res_contains_token(rn, "native")) score += 1;
    if (score > best_score) {
      best_score = score;
      best = i;
    }
  }
  if (best < 0) return NULL;
  if (len != NULL) *len = g_res[best].len;
  if (name_out != NULL) *name_out = g_res[best].name;
  return g_res[best].data;
}

const char *jc_find_resource_url(const char *name) {
  if (name == NULL) return NULL;
  if (name[0] == '/') name++;
  for (int32_t i = 0; i < g_count; i++) {
    if (strcmp(g_res[i].name, name) == 0) return g_res[i].url;
  }
  const char *builtin = NULL;
  if (jc_security_builtin_resource(name, &builtin) >= 0) {
    size_t cap = strlen(name) + 32;
    char *url = (char *)GC_MALLOC(cap);
    snprintf(url, cap, "jrt:/jc-data/%s", name);
    return url;
  }
  return NULL;
}

int32_t jc_resource_exists(int64_t name) {
  if (name == 0) return 0;
  jc_string *s = (jc_string *)(intptr_t)name;
  char buf[512];
  int32_t n = s->length < 511 ? s->length : 511;
  for (int32_t i = 0; i < n; i++) buf[i] = (char)(s->chars[i] < 128 ? s->chars[i] : '?');
  buf[n] = '\0';
  return jc_find_resource(buf, NULL) != NULL;
}

static char *str_utf8(int64_t s) {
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

int64_t jc_resource_bytes(int64_t name) {
  if (name == 0) jc_throw_null();
  int32_t len = 0;
  const char *data = jc_find_resource(str_utf8(name), &len);
  if (data == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  if (len > 0) memcpy(a->data, data, (size_t)len);
  return (int64_t)(intptr_t)a;
}

int64_t jc_resource_stream(int64_t name) {
  if (name == 0) jc_throw_null();
  int32_t len = 0;
  const char *data = jc_find_resource(str_utf8(name), &len);
  if (data == NULL) return 0;
  return jc_input_stream_bytes(data, len);
}

/* --------------------------------------------------------- ServiceLoader */

typedef struct jc_service {
  int64_t list;
  int64_t iface;
  int64_t loader;
  int64_t layer;
} jc_service;

static jc_service *service_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_service *s = *(jc_service **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static void service_check_caller(int64_t iface, jc_class *caller) {
  if (iface == 0 || caller == NULL) return;
  int64_t mod = jc_class_getModule((int64_t)(intptr_t)caller);
  if (mod == 0 || jc_module_canUse(mod, iface)) return;
  const char *cn = ((jc_class *)(intptr_t)iface)->name;
  char dotted[512];
  size_t n = 0;
  if (cn != NULL) {
    for (const char *p = cn; *p != '\0' && n + 1 < sizeof dotted; p++) {
      dotted[n++] = *p == '/' ? '.' : *p;
    }
  }
  dotted[n] = '\0';
  char *modstr = str_utf8(jc_module_toString(mod));
  char msg[1400];
  snprintf(msg, sizeof msg, "%s: %s does not declare `uses`", dotted,
           modstr != NULL ? modstr : "module ?");
  jc_class *err = jc_class_for_name("java/util/ServiceConfigurationError");
  if (err == NULL) err = jc_class_for_name("java/lang/Error");
  jc_throw_class(err, msg);
}

static void service_fill(int64_t iface, int64_t list, int64_t layer) {
  if (iface == 0) return;
  const char *clsName = ((jc_class *)(intptr_t)iface)->name;
  char dotted[512];
  size_t n = 0;
  for (const char *p = clsName; *p != '\0' && n + 1 < sizeof dotted; p++) {
    dotted[n++] = *p == '/' ? '.' : *p;
  }
  dotted[n] = '\0';
  char resName[600];
  snprintf(resName, sizeof resName, "META-INF/services/%s", dotted);
  int32_t len = 0;
  const char *data = jc_find_resource(resName, &len);
  if (data != NULL) {
    int32_t start = 0;
    for (int32_t i = 0; i <= len; i++) {
      if (i < len && data[i] != '\n') continue;
      int32_t end = i;
      while (end > start && (data[end - 1] == '\r' || data[end - 1] == ' ' || data[end - 1] == '\t')) end--;
      int32_t s2 = start;
      while (s2 < end && (data[s2] == ' ' || data[s2] == '\t')) s2++;
      start = i + 1;
      if (s2 >= end || data[s2] == '#') continue;
      char name[512];
      int32_t k = 0;
      for (int32_t j = s2; j < end && k + 1 < (int32_t)sizeof name; j++) {
        name[k++] = data[j] == '.' ? '/' : data[j];
      }
      name[k] = '\0';
      jc_class *impl = jc_class_for_name(name);
      if (impl == NULL) continue; /* not part of the compiled world */
      int64_t obj = jc_reflect_class_newInstance((int64_t)(intptr_t)impl);
      jc_list_add(list, obj);
    }
  }
  /* Providers declared with provides ... in module descriptors. */
  jc_module_service_providers(iface, list, layer);
}

static int64_t service_new(int64_t iface, int64_t loader, int64_t layer,
                           jc_class *caller) {
  if (iface == 0) jc_throw_null();
  service_check_caller(iface, caller);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  service_fill(iface, list, layer);
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/ServiceLoader"));
  jc_service *s = (jc_service *)GC_MALLOC(sizeof(jc_service));
  s->list = list;
  s->iface = iface;
  s->loader = loader;
  s->layer = layer;
  *(jc_service **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_service_load(int64_t iface) {
  return service_new(iface, 0, 0, NULL);
}

int64_t jc_service_load_loader(int64_t iface, int64_t loader) {
  return service_new(iface, loader, 0, NULL);
}

int64_t jc_service_load_layer(int64_t layer, int64_t iface) {
  return service_new(iface, 0, layer, NULL);
}

int64_t jc_service_load_layer_loader(int64_t layer, int64_t iface, int64_t loader) {
  return service_new(iface, loader, layer, NULL);
}

int64_t jc_service_load_caller(int64_t iface, jc_class *caller) {
  return service_new(iface, 0, 0, caller);
}

int64_t jc_service_load_loader_caller(int64_t iface, int64_t loader,
                                      jc_class *caller) {
  return service_new(iface, loader, 0, caller);
}

int64_t jc_service_load_layer_caller(int64_t layer, int64_t iface,
                                     jc_class *caller) {
  return service_new(iface, 0, layer, caller);
}

int64_t jc_service_load_layer_loader_caller(int64_t layer, int64_t iface,
                                            int64_t loader, jc_class *caller) {
  return service_new(iface, loader, layer, caller);
}

int64_t jc_service_findFirst(int64_t o) {
  jc_service *s = service_of(o);
  if (jc_list_size(s->list) > 0) return jc_optional_of(jc_list_get(s->list, 0));
  return jc_optional_empty();
}

void jc_service_reload(int64_t o) {
  jc_service *s = service_of(o);
  jc_list_clear(s->list);
  service_fill(s->iface, s->list, s->layer);
}

int64_t jc_service_iterator(int64_t o) { return jc_list_iterator(service_of(o)->list); }
int64_t jc_service_stream(int64_t o) { return service_of(o)->list; }
