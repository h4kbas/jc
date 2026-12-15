/* Dynamic proxies over the compiled world. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_proxy_method {
  jc_class *iface;
  const char *name;
  const char *desc;
  int32_t access;
  int32_t pcount;
} jc_proxy_method;

static const jc_proxy_method *g_methods;
static int32_t g_count;

void jc_register_proxy_methods(const jc_proxy_method *methods, int32_t count) {
  g_methods = methods;
  g_count = count;
}

int64_t jc_proxy_new(int64_t handler) {
  if (handler == 0) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/Proxy"));
  *(int64_t *)((char *)o + 8) = handler;
  return (int64_t)(intptr_t)o;
}

int64_t jc_proxy_new_instance(int64_t loader, int64_t ifaces, int64_t handler) {
  (void)loader;
  (void)ifaces;
  return jc_proxy_new(handler);
}

int64_t jc_proxy_get_handler(int64_t proxy) {
  if (proxy == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)proxy + 8);
}

int32_t jc_proxy_is_proxy(int64_t cls) {
  if (cls == 0) return 0;
  return strcmp(((jc_class *)(intptr_t)cls)->name, "jc/Proxy") == 0;
}

typedef struct jc_member {
  int32_t kind;
  int32_t access;
  int32_t pcount;
  int32_t offset;
  jc_class *cls;
  const char *name;
  const char *desc;
  void *fn;
  int64_t addr;
} jc_member;

/* jc_proxy_method_at returns the java.lang.reflect.Method for one proxied
 * interface method. */
int64_t jc_proxy_method_at(int32_t index) {
  if (index < 0 || index >= g_count) jc_throw_null();
  const jc_proxy_method *pm = &g_methods[index];
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/lang/reflect/Method"));
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  memset(m, 0, sizeof *m);
  m->kind = 0;
  m->access = pm->access;
  m->pcount = pm->pcount;
  m->cls = pm->iface;
  m->name = pm->name;
  m->desc = pm->desc;
  m->fn = NULL;
  *(jc_member **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}
