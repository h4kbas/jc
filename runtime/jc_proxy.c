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

typedef struct jc_proxy_ifaces {
  int32_t count;
  jc_class **items;
} jc_proxy_ifaces;

static const jc_proxy_method *g_methods;
static int32_t g_count;
static const jc_proxy_method *g_candidates;
static int32_t g_candidate_count;

void jc_register_proxy_methods(const jc_proxy_method *methods, int32_t count) {
  g_methods = methods;
  g_count = count;
}

void jc_register_proxy_candidates(const jc_proxy_method *methods, int32_t count) {
  g_candidates = methods;
  g_candidate_count = count;
}

static jc_proxy_ifaces *proxy_ifaces_of(int64_t proxy) {
  if (proxy == 0) return NULL;
  return *(jc_proxy_ifaces **)((char *)(intptr_t)proxy + 16);
}

int64_t jc_proxy_new(int64_t handler) {
  if (handler == 0) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/Proxy"));
  *(int64_t *)((char *)o + 8) = handler;
  *(int64_t *)((char *)o + 16) = 0;
  return (int64_t)(intptr_t)o;
}

static int class_assignable(jc_class *sub, jc_class *sup) {
  if (sub == NULL || sup == NULL) return 0;
  if (sub == sup) return 1;
  if (sup->name != NULL && strcmp(sup->name, "java/lang/Object") == 0) return 1;
  for (int32_t i = 0; i < sub->interfaces_count; i++) {
    if (class_assignable((jc_class *)sub->interfaces[i], sup)) return 1;
  }
  if (sub->super != NULL) return class_assignable(sub->super, sup);
  return 0;
}

static int candidate_in_scope(const jc_proxy_method *c, const jc_proxy_ifaces *ifs) {
  if (c == NULL || c->iface == NULL || ifs == NULL) return 0;
  for (int32_t i = 0; i < ifs->count; i++) {
    if (class_assignable(ifs->items[i], c->iface)) return 1;
  }
  return 0;
}

static int same_params(const char *a, const char *b) {
  const char *ap = strchr(a, ')');
  const char *bp = strchr(b, ')');
  if (ap == NULL || bp == NULL) return 0;
  size_t alen = (size_t)(ap - a);
  size_t blen = (size_t)(bp - b);
  return alen == blen && strncmp(a, b, alen) == 0;
}

static const char *return_desc(const char *desc) {
  const char *p = strchr(desc, ')');
  return p != NULL ? p + 1 : "";
}

static int desc_strict_subtype(const char *a, const char *b) {
  if (a == NULL || b == NULL) return 0;
  if (strcmp(a, b) == 0) return 0;
  if (a[0] == 'L' && b[0] == 'L') {
    char na[512], nb[512];
    size_t la = strlen(a), lb = strlen(b);
    if (la >= sizeof na || lb >= sizeof nb || la < 3 || lb < 3) return 0;
    memcpy(na, a + 1, la - 2);
    na[la - 2] = '\0';
    memcpy(nb, b + 1, lb - 2);
    nb[lb - 2] = '\0';
    jc_class *ca = jc_class_for_name(na);
    jc_class *cb = jc_class_for_name(nb);
    return class_assignable(ca, cb);
  }
  if (a[0] == '[' && b[0] == '[') return desc_strict_subtype(a + 1, b + 1);
  if (a[0] == '[' && strcmp(b, "Ljava/lang/Object;") == 0) return 1;
  return 0;
}

static int desc_compatible(const char *a, const char *b) {
  if (strcmp(a, b) == 0) return 1;
  return desc_strict_subtype(a, b) || desc_strict_subtype(b, a);
}

static const jc_proxy_method *select_method(const jc_proxy_method *base, const jc_proxy_ifaces *ifs) {
  if (base == NULL || g_candidates == NULL || ifs == NULL) return base;
  const jc_proxy_method *best = NULL;
  for (int32_t i = 0; i < g_candidate_count; i++) {
    const jc_proxy_method *c = &g_candidates[i];
    if (c->name == NULL || c->desc == NULL || base->name == NULL || base->desc == NULL) continue;
    if (strcmp(c->name, base->name) != 0 || !same_params(c->desc, base->desc)) continue;
    if (!candidate_in_scope(c, ifs)) continue;
    if (best == NULL) {
      best = c;
      continue;
    }
    const char *cr = return_desc(c->desc);
    const char *br = return_desc(best->desc);
    if (desc_strict_subtype(cr, br)) {
      best = c;
      continue;
    }
    if (strcmp(cr, br) == 0 &&
        class_assignable(c->iface, best->iface) &&
        !class_assignable(best->iface, c->iface)) {
      best = c;
    }
  }
  return best != NULL ? best : base;
}

static void validate_proxy_ifaces(const jc_proxy_ifaces *ifs) {
  for (int32_t i = 0; i < ifs->count; i++) {
    if (ifs->items[i] == NULL) jc_throw_null();
    if ((ifs->items[i]->access_flags & 0x0200) == 0) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not an interface");
    }
    for (int32_t j = 0; j < i; j++) {
      if (ifs->items[j] == ifs->items[i]) {
        jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "repeated interface");
      }
    }
  }
  if (g_candidates == NULL) return;
  for (int32_t i = 0; i < g_candidate_count; i++) {
    const jc_proxy_method *a = &g_candidates[i];
    if (!candidate_in_scope(a, ifs) || a->name == NULL || a->desc == NULL) continue;
    for (int32_t j = i + 1; j < g_candidate_count; j++) {
      const jc_proxy_method *b = &g_candidates[j];
      if (!candidate_in_scope(b, ifs) || b->name == NULL || b->desc == NULL) continue;
      if (strcmp(a->name, b->name) != 0 || !same_params(a->desc, b->desc)) continue;
      if (!desc_compatible(return_desc(a->desc), return_desc(b->desc))) {
        jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                       "methods with same signature but unrelated return types");
      }
    }
  }
}

int64_t jc_proxy_new_instance(int64_t loader, int64_t ifaces, int64_t handler) {
  (void)loader;
  if (ifaces == 0) jc_throw_null();
  jc_array *arr = (jc_array *)(intptr_t)ifaces;
  int32_t count = arr->length;
  jc_proxy_ifaces *state = (jc_proxy_ifaces *)GC_MALLOC(sizeof(jc_proxy_ifaces));
  if (state == NULL) jc_throw_class(jc_class_for_name("java/lang/OutOfMemoryError"), "proxy interfaces");
  state->count = count;
  state->items = count > 0 ? (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)count) : NULL;
  for (int32_t i = 0; i < count; i++) {
    int64_t raw = 0;
    memcpy(&raw, arr->data + (size_t)i * 8, sizeof raw);
    state->items[i] = (jc_class *)(intptr_t)raw;
  }
  validate_proxy_ifaces(state);
  int64_t proxy = jc_proxy_new(handler);
  *(int64_t *)((char *)(intptr_t)proxy + 16) = (int64_t)(intptr_t)state;
  return proxy;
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

/* jc_proxy_method_describe exposes a proxied method's name and descriptor to
 * runtime interface handlers such as JNA's Native.load adapter. */
int32_t jc_proxy_method_describe(int64_t methodObj, const char **name, const char **desc) {
  if (methodObj == 0) return 0;
  jc_object *o = (jc_object *)(intptr_t)methodObj;
  jc_member *m = (jc_member *)(intptr_t)*(int64_t *)((char *)o + 8);
  if (m == NULL || m->name == NULL || m->desc == NULL) return 0;
  if (name != NULL) *name = m->name;
  if (desc != NULL) *desc = m->desc;
  return 1;
}

/* jc_proxy_method_at returns the java.lang.reflect.Method for one proxied
 * interface method, resolved against the interfaces requested for this proxy. */
int64_t jc_proxy_method_at(int64_t proxy, int32_t index) {
  if (index < 0 || index >= g_count) jc_throw_null();
  const jc_proxy_method *base = &g_methods[index];
  const jc_proxy_method *pm = select_method(base, proxy_ifaces_of(proxy));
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
