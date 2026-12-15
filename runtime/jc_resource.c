/* Classpath resources and java.util.ServiceLoader for the closed world. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_resource {
  const char *name;
  const char *data;
  int32_t len;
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

/* Class.getResourceAsStream resolves names without a leading slash relative
 * to the class's package. */
int64_t jc_class_resource_stream(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  char *n = str_utf8(name);
  if (n[0] == '/') return jc_resource_stream(name);
  const char *clsName = ((jc_class *)(intptr_t)cls)->name;
  const char *slash = strrchr(clsName, '/');
  char buf[512];
  if (slash == NULL) {
    snprintf(buf, sizeof buf, "%s", n);
  } else {
    size_t pkg = (size_t)(slash - clsName) + 1;
    snprintf(buf, sizeof buf, "%.*s%s", (int)pkg, clsName, n);
  }
  int32_t len = 0;
  const char *data = jc_find_resource(buf, &len);
  if (data == NULL) return 0;
  return jc_input_stream_bytes(data, len);
}

int64_t jc_classloader_resource_stream(int64_t loader, int64_t name) {
  (void)loader;
  return jc_resource_stream(name);
}

int64_t jc_classloader_getSystem(void) {
  static int64_t system_loader;
  if (system_loader == 0) {
    jc_class *k = jc_class_for_name("java/lang/ClassLoader");
    if (k == NULL) return 0;
    system_loader = (int64_t)(intptr_t)jc_alloc(k);
  }
  return system_loader;
}

/* --------------------------------------------------------- ServiceLoader */

typedef struct jc_service {
  int64_t list;
} jc_service;

static jc_service *service_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_service *s = *(jc_service **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

int64_t jc_service_load(int64_t iface) {
  if (iface == 0) jc_throw_null();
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
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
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
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/ServiceLoader"));
  jc_service *s = (jc_service *)GC_MALLOC(sizeof(jc_service));
  s->list = list;
  *(jc_service **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_service_load_loader(int64_t iface, int64_t loader) {
  (void)loader;
  return jc_service_load(iface);
}

int64_t jc_service_iterator(int64_t o) { return jc_list_iterator(service_of(o)->list); }
int64_t jc_service_stream(int64_t o) { return service_of(o)->list; }
