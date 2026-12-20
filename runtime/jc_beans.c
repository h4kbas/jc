/* java.beans: events, descriptors, Introspector, PropertyEditor, EventHandler,
   statements/expressions and XMLEncoder/XMLDecoder. */
#include "jc.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- helpers */

static int64_t str_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t str_cstr(const char *b) { return b ? str_new(b, (int32_t)strlen(b)) : 0; }

static char *dup_c(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *to_utf8(int64_t s) {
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

static int obj_str_eq(int64_t s, const char *c) {
  if (s == 0 || c == NULL) return 0;
  char *u = to_utf8(s);
  return strcmp(u, c) == 0;
}

static int obj_str_eq_obj(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_str_equals(a, b);
}

static void throw_exc(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}

static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void *state_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(void **)((char *)(intptr_t)o + 8);
}

static void set_state(int64_t o, void *p) {
  if (o == 0) jc_throw_null();
  *(void **)((char *)(intptr_t)o + 8) = p;
}

static void *ensure_state(int64_t o, size_t size) {
  if (o == 0) jc_throw_null();
  void *p = *(void **)((char *)(intptr_t)o + 8);
  if (p == NULL) {
    p = GC_MALLOC(size);
    memset(p, 0, size);
    *(void **)((char *)(intptr_t)o + 8) = p;
  }
  return p;
}

/* EventObject stores its source field at offset 8; event subclasses keep
   their runtime state pointer in the next slot so both layouts coexist. */
static void *state16_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(void **)((char *)(intptr_t)o + 16);
}

static void *ensure_state16(int64_t o, size_t size) {
  if (o == 0) jc_throw_null();
  void **slot = (void **)((char *)(intptr_t)o + 16);
  if (*slot == NULL) {
    void *p = GC_MALLOC(size);
    memset(p, 0, size);
    *slot = p;
  }
  return *slot;
}

static int64_t new_array_ref(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static int64_t new_object_array(int32_t n) {
  return new_array_ref("[Ljava/lang/Object;", n);
}

static int32_t array_len(int64_t a) {
  if (a == 0) return 0;
  return ((jc_array *)(intptr_t)a)->length;
}

static int64_t array_get(int64_t a, int32_t i) {
  if (a == 0) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  return *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size);
}

static void array_set(int64_t a, int32_t i, int64_t v) {
  if (a == 0) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size) = v;
}

static int64_t new_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  if (l != 0) jc_list_init(l);
  return l;
}

static int64_t new_map(void) {
  int64_t m = new_obj("java/util/HashMap");
  if (m != 0) jc_map_init(m);
  return m;
}

static int64_t class_name_obj(jc_class *k) {
  return k ? jc_class_getName(k) : str_cstr("");
}

static const char *class_name_c(jc_class *k) {
  return k && k->name ? k->name : "";
}

static int class_is_subclass(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

static int64_t boxed_boolean(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Boolean"), v ? 1 : 0);
}
static int64_t boxed_int(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Integer"), (int64_t)v);
}
static int64_t boxed_long(int64_t v) {
  return jc_box(jc_class_for_name("java/lang/Long"), v);
}
static int64_t boxed_char(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Character"), (int64_t)v);
}
static int64_t boxed_byte(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Byte"), (int64_t)(int8_t)v);
}
static int64_t boxed_short(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Short"), (int64_t)(int16_t)v);
}
static int64_t boxed_float(int64_t bits) {
  return jc_box(jc_class_for_name("java/lang/Float"), bits);
}
static int64_t boxed_double(int64_t bits) {
  return jc_box(jc_class_for_name("java/lang/Double"), bits);
}

/* Return the number of parameters in a method descriptor. */
static int32_t desc_param_count(const char *d) {
  if (!d) return 0;
  const char *p = strchr(d, '(');
  if (!p) return 0;
  p++;
  int32_t n = 0;
  while (*p && *p != ')') {
    while (*p == '[') p++;
    if (*p == 'L') {
      while (*p && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p) p++;
    n++;
  }
  return n;
}

static char desc_return_kind(const char *d) {
  if (!d) return 'V';
  const char *p = strchr(d, ')');
  if (!p) return 'V';
  p++;
  if (*p == '[' || *p == 'L') return 'L';
  return *p;
}

/* Search compiled reflection metadata for an enclosing instance method. */
static int64_t find_method_obj(jc_class *start, const char *name, int32_t argc, int32_t static_ok) {
  for (jc_class *c = start; c != NULL; c = c->super) {
    int64_t arr = jc_reflect_getDeclaredMethods((int64_t)(intptr_t)c);
    int32_t n = array_len(arr);
    for (int32_t i = 0; i < n; i++) {
      int64_t m = array_get(arr, i);
      const char *mn = jc_member_name_c(m);
      if (!mn || strcmp(mn, name) != 0) continue;
      int32_t mods = jc_reflect_member_modifiers(m);
      if (!static_ok && (mods & 0x0008)) continue;
      if ((mods & 0x0008) && static_ok != 2) continue;
      if (argc >= 0 && desc_param_count(jc_member_desc_c(m)) != argc) continue;
      return m;
    }
  }
  return 0;
}

static int64_t invoke_method(int64_t method, int64_t receiver, int64_t args) {
  if (method == 0) return 0;
  return jc_reflect_method_invoke(method, receiver, args);
}

/* Call a method on an object by name and boxed argument list. */
static int64_t call_named_method(int64_t target, const char *name, int64_t args) {
  if (target == 0) return 0;
  int32_t argc = array_len(args);
  int64_t m = find_method_obj(jc_class_of(target), name, argc, 0);
  if (m == 0) return 0;
  return invoke_method(m, target, args);
}

static int64_t object_to_string_obj(int64_t o) {
  if (o == 0) return str_cstr("null");
  /* Try compiled toString override, falling back to runtime helper. */
  int64_t m = find_method_obj(jc_class_of(o), "toString", 0, 0);
  if (m != 0) {
    int64_t r = invoke_method(m, o, 0);
    if (r != 0) return r;
  }
  return jc_obj_toString(o);
}

static int32_t equals_obj(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a);
  if (ka == jc_class_for_name("java/lang/String")) return jc_str_equals(a, b);
  int64_t m = find_method_obj(ka, "equals", 1, 0);
  if (m != 0) {
    int64_t args = new_object_array(1);
    array_set(args, 0, b);
    int64_t r = invoke_method(m, a, args);
    return r != 0;
  }
  return jc_obj_equals(a, b);
}

/* ---------------------------------------------------------------- EventObject */

int64_t jc_evt_getSource(int64_t o) {
  if (o == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

void jc_evt_init(int64_t o, int64_t source) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = source;
}

int64_t jc_evt_toString(int64_t o) {
  int64_t source = jc_evt_getSource(o);
  jc_class *k = jc_class_of(o);
  char buf[512];
  size_t n = 0;
  const char *cn = k ? k->name : "java/lang/Object";
  for (; *cn && n + 1 < sizeof buf; cn++) buf[n++] = *cn == '/' ? '.' : *cn;
  size_t p = 0;
  char out[1024];
  for (size_t i = 0; i < n && p + 1 < sizeof out; i++) out[p++] = buf[i];
  const char *mid = "[source=";
  for (size_t i = 0; mid[i] && p + 1 < sizeof out; i++) out[p++] = mid[i];
  if (source) {
    int64_t s = object_to_string_obj(source);
    char *u = to_utf8(s);
    for (size_t i = 0; u && u[i] && p + 1 < sizeof out; i++) out[p++] = u[i];
  } else {
    const char *nul = "null";
    for (size_t i = 0; nul[i] && p + 1 < sizeof out; i++) out[p++] = nul[i];
  }
  if (p + 1 < sizeof out) out[p++] = ']';
  out[p] = 0;
  return str_new(out, (int32_t)p);
}

/* EventListenerProxy */
typedef struct bean_listener_proxy {
  int64_t listener;
} bean_listener_proxy;

void jc_elp_init(int64_t o, int64_t listener) {
  bean_listener_proxy *p = (bean_listener_proxy *)ensure_state(o, sizeof(*p));
  p->listener = listener;
}
int64_t jc_elp_getListener(int64_t o) {
  bean_listener_proxy *p = (bean_listener_proxy *)state_of(o);
  return p ? p->listener : 0;
}

/* --------------------------------------------------------- PropertyChangeEvent */

typedef struct bean_pcevent {
  int64_t source;
  int64_t property;
  int64_t oldv;
  int64_t newv;
  int64_t propagation;
  int32_t index;
  int32_t indexed;
} bean_pcevent;

static bean_pcevent *pce_of(int64_t o) {
  bean_pcevent *e = (bean_pcevent *)state16_of(o);
  if (e == NULL) jc_throw_null();
  return e;
}

static int64_t make_pcevent(int64_t source, int64_t prop, int64_t oldv, int64_t newv) {
  int64_t o = new_obj("java/beans/PropertyChangeEvent");
  bean_pcevent *e = (bean_pcevent *)ensure_state16(o, sizeof(*e));
  jc_evt_init(o, source);
  e->source = source;
  e->property = prop;
  e->oldv = oldv;
  e->newv = newv;
  return o;
}

static int64_t make_ipcevent(int64_t source, int64_t prop, int64_t oldv, int64_t newv, int32_t idx) {
  int64_t o = new_obj("java/beans/IndexedPropertyChangeEvent");
  bean_pcevent *e = (bean_pcevent *)ensure_state16(o, sizeof(*e));
  jc_evt_init(o, source);
  e->source = source;
  e->property = prop;
  e->oldv = oldv;
  e->newv = newv;
  e->index = idx;
  e->indexed = 1;
  return o;
}

void jc_pce_init(int64_t o, int64_t source, int64_t prop, int64_t oldv, int64_t newv) {
  bean_pcevent *e = (bean_pcevent *)ensure_state16(o, sizeof(*e));
  jc_evt_init(o, source);
  e->source = source;
  e->property = prop;
  e->oldv = oldv;
  e->newv = newv;
}
int64_t jc_pce_getPropertyName(int64_t o) { return pce_of(o)->property; }
int64_t jc_pce_getNewValue(int64_t o) { return pce_of(o)->newv; }
int64_t jc_pce_getOldValue(int64_t o) { return pce_of(o)->oldv; }
void jc_pce_setPropagationId(int64_t o, int64_t v) { pce_of(o)->propagation = v; }
int64_t jc_pce_getPropagationId(int64_t o) { return pce_of(o)->propagation; }
int64_t jc_pce_toString(int64_t o) {
  bean_pcevent *e = pce_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, str_cstr("java.beans.PropertyChangeEvent[propertyName="));
  if (e->property) jc_sb_append_str(sb, e->property);
  jc_sb_append_str(sb, str_cstr("; oldValue="));
  if (e->oldv) jc_sb_append_str(sb, object_to_string_obj(e->oldv));
  else jc_sb_append_str(sb, str_cstr("null"));
  jc_sb_append_str(sb, str_cstr("; newValue="));
  if (e->newv) jc_sb_append_str(sb, object_to_string_obj(e->newv));
  else jc_sb_append_str(sb, str_cstr("null"));
  jc_sb_append_str(sb, str_cstr("; propagationId="));
  if (e->propagation) jc_sb_append_str(sb, object_to_string_obj(e->propagation));
  else jc_sb_append_str(sb, str_cstr("null"));
  jc_sb_append_str(sb, str_cstr("; source="));
  if (e->source) jc_sb_append_str(sb, object_to_string_obj(e->source));
  else jc_sb_append_str(sb, str_cstr("null"));
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

void jc_ipce_init(int64_t o, int64_t source, int64_t prop, int64_t oldv, int64_t newv, int32_t idx) {
  bean_pcevent *e = (bean_pcevent *)ensure_state16(o, sizeof(*e));
  jc_evt_init(o, source);
  e->source = source;
  e->property = prop;
  e->oldv = oldv;
  e->newv = newv;
  e->index = idx;
  e->indexed = 1;
}
int32_t jc_ipce_getIndex(int64_t o) { return pce_of(o)->index; }

/* PropertyVetoException: extra field at offset 40 (first slot after Throwable). */
static int64_t *pve_event_slot(int64_t o) {
  return (int64_t *)((char *)(intptr_t)o + 40);
}
void jc_pve_init(int64_t o, int64_t msg, int64_t ev) {
  jc_throwable_init(o, msg);
  *pve_event_slot(o) = ev;
}
int64_t jc_pve_getEvent(int64_t o) { return *pve_event_slot(o); }

/* ---------------------------------------------------------- Change support */

typedef struct bean_prop_listeners {
  int64_t name;
  int32_t n, cap;
  int64_t *items;
} bean_prop_listeners;

typedef struct bean_support {
  int64_t source;
  int32_t nglob, capglob;
  int64_t *glob;
  int32_t nprop, capprop;
  bean_prop_listeners *props;
} bean_support;

static bean_support *support_of(int64_t o) {
  return (bean_support *)state_of(o);
}

static bean_support *support_ensure(int64_t o) {
  bean_support *s = (bean_support *)ensure_state(o, sizeof(bean_support));
  return s;
}

static void add_to_vec(int64_t **vec, int32_t *n, int32_t *cap, int64_t v) {
  for (int32_t i = 0; i < *n; i++) if ((*vec)[i] == v) return;
  if (*n == *cap) {
    int32_t nc = *cap ? *cap * 2 : 4;
    int64_t *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (*n > 0) memcpy(nv, *vec, sizeof(int64_t) * (size_t)(*n));
    *vec = nv;
    *cap = nc;
  }
  (*vec)[(*n)++] = v;
}

static int remove_from_vec(int64_t *vec, int32_t *n, int64_t v) {
  int removed = 0;
  for (int32_t i = 0; i < *n;) {
    if (vec[i] == v) {
      for (int32_t j = i + 1; j < *n; j++) vec[j - 1] = vec[j];
      (*n)--;
      removed = 1;
    } else {
      i++;
    }
  }
  return removed;
}

static bean_prop_listeners *find_prop(bean_support *s, int64_t name, int create) {
  for (int32_t i = 0; i < s->nprop; i++) {
    if (obj_str_eq_obj(s->props[i].name, name)) return &s->props[i];
  }
  if (!create) return NULL;
  if (s->nprop == s->capprop) {
    int32_t nc = s->capprop ? s->capprop * 2 : 4;
    bean_prop_listeners *np = (bean_prop_listeners *)GC_MALLOC(sizeof(bean_prop_listeners) * (size_t)nc);
    if (s->nprop > 0) memcpy(np, s->props, sizeof(bean_prop_listeners) * (size_t)s->nprop);
    s->props = np;
    s->capprop = nc;
  }
  bean_prop_listeners *p = &s->props[s->nprop++];
  memset(p, 0, sizeof(*p));
  p->name = name;
  return p;
}

static void support_add(bean_support *s, int64_t name, int64_t listener) {
  if (listener == 0) return;
  if (name == 0) add_to_vec(&s->glob, &s->nglob, &s->capglob, listener);
  else {
    bean_prop_listeners *p = find_prop(s, name, 1);
    add_to_vec(&p->items, &p->n, &p->cap, listener);
  }
}
static void support_remove(bean_support *s, int64_t name, int64_t listener) {
  if (listener == 0) return;
  if (name == 0) remove_from_vec(s->glob, &s->nglob, listener);
  else {
    bean_prop_listeners *p = find_prop(s, name, 0);
    if (p) remove_from_vec(p->items, &p->n, listener);
  }
}

void jc_vclp_init(int64_t o, int64_t name, int64_t listener);
void jc_pclp_init(int64_t o, int64_t name, int64_t listener);
static int64_t make_listener_proxy(int64_t name, int64_t listener, int32_t veto);

static int64_t support_listener_array(bean_support *s, int64_t name, const char *arrcls, int32_t veto) {
  int32_t total = 0;
  if (name == 0) {
    total = s->nglob;
    for (int32_t j = 0; j < s->nprop; j++) total += s->props[j].n;
  } else {
    bean_prop_listeners *p = find_prop(s, name, 0);
    if (p) total = p->n;
  }
  int64_t arr = new_array_ref(arrcls, total);
  int32_t k = 0;
  if (name == 0) {
    for (int32_t i = 0; i < s->nglob; i++) array_set(arr, k++, s->glob[i]);
    for (int32_t j = 0; j < s->nprop; j++) {
      bean_prop_listeners *p = &s->props[j];
      for (int32_t i = 0; i < p->n; i++)
        array_set(arr, k++, make_listener_proxy(p->name, p->items[i], veto));
    }
  } else {
    bean_prop_listeners *p = find_prop(s, name, 0);
    if (p) for (int32_t i = 0; i < p->n; i++) array_set(arr, k++, p->items[i]);
  }
  return arr;
}

static int support_has(bean_support *s, int64_t name) {
  if (s->nglob > 0) return 1;
  bean_prop_listeners *p = find_prop(s, name, 0);
  return p && p->n > 0;
}

/* Call a listener interface method; vetoable mode catches PropertyVetoException. */
static int64_t call_listener(int64_t listener, const char *iface, const char *method,
                             int64_t evt, int32_t catch_veto) {
  jc_class *ik = jc_class_for_name(iface);
  if (ik == NULL || listener == 0) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(listener), ik, method,
                                "(Ljava/beans/PropertyChangeEvent;)V");
  if (fn == NULL) return 0;
  if (!catch_veto) {
    ((void (*)(int64_t, int64_t))fn)(listener, evt);
    return 0;
  }
  int64_t args[2] = {listener, evt};
  int64_t exc = 0;
  jc_java_call_caught(fn, 2, args, 0, NULL, &exc);
  return exc;
}

static int32_t veto_handler_pending(int64_t v);
static void support_fire(bean_support *s, int64_t evt, const char *iface, const char *method,
                         int32_t veto_mode) {
  if (s == 0) return;
  bean_pcevent *e = pce_of(evt);
  int32_t ng = s->nglob;
  int64_t *glob = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(ng > 0 ? ng : 1));
  if (ng > 0) memcpy(glob, s->glob, sizeof(int64_t) * (size_t)ng);
  int64_t veto = 0;
  for (int32_t i = 0; i < ng; i++) {
    int64_t ex = call_listener(glob[i], iface, method, evt, veto_mode);
    if (ex && veto == 0) veto = ex;
  }
  bean_prop_listeners *p = e->property ? find_prop(s, e->property, 0) : NULL;
  if (p && p->n > 0) {
    int32_t np = p->n;
    int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)np);
    memcpy(items, p->items, sizeof(int64_t) * (size_t)np);
    for (int32_t i = 0; i < np; i++) {
      int64_t ex = call_listener(items[i], iface, method, evt, veto_mode);
      if (ex && veto == 0) veto = ex;
    }
  }
  if (veto_handler_pending(veto)) jc_throw(veto);
}

static int32_t veto_handler_pending(int64_t v) { return v != 0; }

void jc_pcs_init(int64_t o, int64_t source) {
  bean_support *s = support_ensure(o);
  s->source = source;
}
void jc_vcs_init(int64_t o, int64_t source) {
  bean_support *s = support_ensure(o);
  s->source = source;
}
#define DEFINE_PCS_FUNCS(prefix, iface, method) \
void prefix##_add(int64_t o, int64_t l) { support_add(support_ensure(o), 0, l); } \
void prefix##_remove(int64_t o, int64_t l) { support_remove(support_ensure(o), 0, l); } \
void prefix##_add_prop(int64_t o, int64_t name, int64_t l) { support_add(support_ensure(o), name, l); } \
void prefix##_remove_prop(int64_t o, int64_t name, int64_t l) { support_remove(support_ensure(o), name, l); } \
int32_t prefix##_hasListeners(int64_t o, int64_t name) { return support_has(support_ensure(o), name); }

DEFINE_PCS_FUNCS(jc_pcs, "java/beans/PropertyChangeListener", "propertyChange")
DEFINE_PCS_FUNCS(jc_vcs, "java/beans/VetoableChangeListener", "vetoableChange")

static int64_t make_listener_proxy(int64_t name, int64_t listener, int32_t veto) {
  int64_t p = new_obj(veto ? "java/beans/VetoableChangeListenerProxy"
                           : "java/beans/PropertyChangeListenerProxy");
  if (veto) jc_vclp_init(p, name, listener);
  else jc_pclp_init(p, name, listener);
  return p;
}
int64_t jc_pcs_listeners(int64_t o) {
  return support_listener_array(support_ensure(o), 0, "[Ljava/beans/PropertyChangeListener;", 0);
}
int64_t jc_pcs_listeners_prop(int64_t o, int64_t name) {
  return support_listener_array(support_ensure(o), name, "[Ljava/beans/PropertyChangeListener;", 0);
}
int64_t jc_vcs_listeners(int64_t o) {
  return support_listener_array(support_ensure(o), 0, "[Ljava/beans/VetoableChangeListener;", 1);
}
int64_t jc_vcs_listeners_prop(int64_t o, int64_t name) {
  return support_listener_array(support_ensure(o), name, "[Ljava/beans/VetoableChangeListener;", 1);
}

static void fire_obj(bean_support *s, int64_t name, int64_t oldv, int64_t newv, int32_t veto) {
  if (oldv != 0 && newv != 0 && equals_obj(oldv, newv)) return;
  int64_t evt = make_pcevent(s->source, name, oldv, newv);
  if (veto) support_fire(s, evt, "java/beans/VetoableChangeListener", "vetoableChange", 1);
  else support_fire(s, evt, "java/beans/PropertyChangeListener", "propertyChange", 0);
}

void jc_pcs_fire_obj(int64_t o, int64_t name, int64_t oldv, int64_t newv) {
  fire_obj(support_ensure(o), name, oldv, newv, 0);
}
void jc_vcs_fire_obj(int64_t o, int64_t name, int64_t oldv, int64_t newv) {
  fire_obj(support_ensure(o), name, oldv, newv, 1);
}
void jc_pcs_fire_int(int64_t o, int64_t name, int32_t oldv, int32_t newv) {
  fire_obj(support_ensure(o), name, boxed_int(oldv), boxed_int(newv), 0);
}
void jc_vcs_fire_int(int64_t o, int64_t name, int32_t oldv, int32_t newv) {
  fire_obj(support_ensure(o), name, boxed_int(oldv), boxed_int(newv), 1);
}
void jc_pcs_fire_bool(int64_t o, int64_t name, int32_t oldv, int32_t newv) {
  fire_obj(support_ensure(o), name, boxed_boolean(oldv), boxed_boolean(newv), 0);
}
void jc_vcs_fire_bool(int64_t o, int64_t name, int32_t oldv, int32_t newv) {
  fire_obj(support_ensure(o), name, boxed_boolean(oldv), boxed_boolean(newv), 1);
}
void jc_pcs_fire_evt(int64_t o, int64_t evt) {
  support_fire(support_ensure(o), evt, "java/beans/PropertyChangeListener", "propertyChange", 0);
}
void jc_vcs_fire_evt(int64_t o, int64_t evt) {
  support_fire(support_ensure(o), evt, "java/beans/VetoableChangeListener", "vetoableChange", 1);
}
static void fire_indexed(bean_support *s, int64_t name, int32_t idx, int64_t oldv, int64_t newv) {
  if (oldv != 0 && newv != 0 && equals_obj(oldv, newv)) return;
  int64_t evt = make_ipcevent(s->source, name, oldv, newv, idx);
  support_fire(s, evt, "java/beans/PropertyChangeListener", "propertyChange", 0);
}
void jc_pcs_fire_idx_obj(int64_t o, int64_t name, int32_t idx, int64_t oldv, int64_t newv) {
  fire_indexed(support_ensure(o), name, idx, oldv, newv);
}
void jc_pcs_fire_idx_int(int64_t o, int64_t name, int32_t idx, int32_t oldv, int32_t newv) {
  fire_indexed(support_ensure(o), name, idx, boxed_int(oldv), boxed_int(newv));
}
void jc_pcs_fire_idx_bool(int64_t o, int64_t name, int32_t idx, int32_t oldv, int32_t newv) {
  fire_indexed(support_ensure(o), name, idx, boxed_boolean(oldv), boxed_boolean(newv));
}

/* Listener proxies */
typedef struct bean_proxy_listener {
  int64_t listener;
  int64_t property_name;
} bean_proxy_listener;

void jc_pclp_init(int64_t o, int64_t name, int64_t listener) {
  bean_proxy_listener *p = (bean_proxy_listener *)ensure_state(o, sizeof(*p));
  p->property_name = name;
  p->listener = listener;
}
int64_t jc_pclp_getPropertyName(int64_t o) {
  bean_proxy_listener *p = (bean_proxy_listener *)state_of(o);
  return p ? p->property_name : 0;
}
void jc_pclp_propertyChange(int64_t o, int64_t evt) {
  bean_proxy_listener *p = (bean_proxy_listener *)state_of(o);
  if (p && p->listener) call_listener(p->listener, "java/beans/PropertyChangeListener", "propertyChange", evt, 0);
}
void jc_vclp_init(int64_t o, int64_t name, int64_t listener) {
  bean_proxy_listener *p = (bean_proxy_listener *)ensure_state(o, sizeof(*p));
  p->property_name = name;
  p->listener = listener;
}
int64_t jc_vclp_getPropertyName(int64_t o) {
  bean_proxy_listener *p = (bean_proxy_listener *)state_of(o);
  return p ? p->property_name : 0;
}
void jc_vclp_vetoableChange(int64_t o, int64_t evt) {
  bean_proxy_listener *p = (bean_proxy_listener *)state_of(o);
  if (!p || !p->listener) return;
  int64_t ex = call_listener(p->listener, "java/beans/VetoableChangeListener", "vetoableChange", evt, 1);
  if (ex) jc_throw(ex);
}

/* ------------------------------------------------------ Feature descriptors */

typedef struct bean_feature {
  int64_t name;
  int64_t display_name;
  int64_t short_desc;
  int64_t bean_class;
  int64_t customizer;
  int64_t editor_class;
  int32_t expert, hidden, preferred;
  int32_t bound, constrained;
  int32_t unicast, in_default, indexed;
  int32_t _pad;
  int64_t read_m, write_m, idx_read_m, idx_write_m;
  int64_t prop_type, idx_prop_type;
  int64_t listener_type, add_m, remove_m, get_m;
  int64_t listener_methods;
  int64_t method_m;
  int64_t param_descs;
  int64_t attrs;
} bean_feature;

static bean_feature *fd_of(int64_t o) {
  bean_feature *f = (bean_feature *)state_of(o);
  if (f == NULL) jc_throw_null();
  return f;
}
static bean_feature *fd_ensure(int64_t o) {
  bean_feature *f = (bean_feature *)ensure_state(o, sizeof(bean_feature));
  if (f->in_default == 0 && f->unicast == 0) {
    /* default flags: inDefaultEventSet defaults to true for EventSetDescriptor */
  }
  return f;
}

void jc_feat_init(int64_t o) { (void)fd_ensure(o); }
int64_t jc_fd_getName(int64_t o) { return fd_of(o)->name; }
void jc_fd_setName(int64_t o, int64_t v) { fd_of(o)->name = v; }
int64_t jc_fd_getDisplayName(int64_t o) {
  bean_feature *f = fd_of(o);
  return f->display_name ? f->display_name : f->name;
}
void jc_fd_setDisplayName(int64_t o, int64_t v) { fd_of(o)->display_name = v; }
int32_t jc_fd_isExpert(int64_t o) { return fd_of(o)->expert; }
void jc_fd_setExpert(int64_t o, int32_t v) { fd_of(o)->expert = v != 0; }
int32_t jc_fd_isHidden(int64_t o) { return fd_of(o)->hidden; }
void jc_fd_setHidden(int64_t o, int32_t v) { fd_of(o)->hidden = v != 0; }
int32_t jc_fd_isPreferred(int64_t o) { return fd_of(o)->preferred; }
void jc_fd_setPreferred(int64_t o, int32_t v) { fd_of(o)->preferred = v != 0; }
int64_t jc_fd_getShortDescription(int64_t o) {
  bean_feature *f = fd_of(o);
  return f->short_desc ? f->short_desc : (f->display_name ? f->display_name : f->name);
}
void jc_fd_setShortDescription(int64_t o, int64_t v) { fd_of(o)->short_desc = v; }
void jc_fd_setValue(int64_t o, int64_t key, int64_t val) {
  bean_feature *f = fd_ensure(o);
  if (f->attrs == 0) f->attrs = new_map();
  if (key != 0) jc_map_put(f->attrs, key, val);
}
int64_t jc_fd_getValue(int64_t o, int64_t key) {
  bean_feature *f = fd_of(o);
  if (!f->attrs || key == 0) return 0;
  return jc_map_get(f->attrs, key);
}
int64_t jc_fd_attributeNames(int64_t o) {
  bean_feature *f = fd_of(o);
  int64_t list = new_list();
  if (f->attrs != 0) {
    int64_t set = new_obj("jc/EntryEnum");
    (void)set;
    /* Iterate map keys directly using the runtime map layout. */
    jc_map *m = (jc_map *)(intptr_t)f->attrs;
    for (int32_t i = 0; i < m->size; i++) jc_list_add(list, m->keys[i]);
  }
  int64_t en = new_obj("jc/EntryEnum");
  *(int64_t *)((char *)(intptr_t)en + 8) = list;
  *(int32_t *)((char *)(intptr_t)en + 16) = 0;
  return en;
}
int64_t jc_fd_toString(int64_t o) {
  bean_feature *f = fd_of(o);
  int64_t sb = jc_sb_new();
  const char *cn = jc_class_of(o)->name;
  for (; *cn; cn++) jc_sb_append_char(sb, *cn == '/' ? '.' : *cn);
  jc_sb_append_char(sb, '[');
  if (f->name) { jc_sb_append_str(sb, str_cstr("name=")); jc_sb_append_str(sb, f->name); }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

/* BeanDescriptor */
void jc_bd_init(int64_t o, int64_t bean_class) {
  bean_feature *f = fd_ensure(o);
  f->bean_class = bean_class;
}
void jc_bd_init_custom(int64_t o, int64_t bean_class, int64_t customizer) {
  bean_feature *f = fd_ensure(o);
  f->bean_class = bean_class;
  f->customizer = customizer;
}
int64_t jc_bd_getBeanClass(int64_t o) { return fd_of(o)->bean_class; }
int64_t jc_bd_getCustomizerClass(int64_t o) { return fd_of(o)->customizer; }

/* PropertyDescriptor / IndexedPropertyDescriptor */
static int64_t desc_type_of(int64_t method) {
  if (method == 0) return 0;
  return jc_reflect_member_type(method);
}

static void pd_setup_type(bean_feature *f, int64_t method, int32_t indexed, int32_t param_idx) {
  if (method == 0) return;
  const char *d = jc_member_desc_c(method);
  const char *p = strchr(d, '(');
  if (!p) return;
  p++;
  int32_t count = desc_param_count(d);
  if (indexed) {
    /* return type of getX(int) or second parameter of setX(int, T) */
    if (desc_return_kind(d) != 'V') {
      f->idx_prop_type = jc_reflect_member_type(method);
    } else if (count == 2) {
      /* extract second parameter class */
      int64_t params = jc_reflect_member_params(method);
      if (array_len(params) >= 2) f->idx_prop_type = array_get(params, 1);
    }
  } else {
    if (desc_return_kind(d) != 'V') {
      f->prop_type = jc_reflect_member_type(method);
    } else if (count == 1 && param_idx == 0) {
      int64_t params = jc_reflect_member_params(method);
      if (array_len(params) >= 1) f->prop_type = array_get(params, 0);
    }
  }
}

static void pd_init_common(int64_t o, int64_t name, int64_t bean_class) {
  bean_feature *f = fd_ensure(o);
  f->name = name;
  f->bean_class = bean_class;
  if (bean_class != 0) {
    jc_class *c = (jc_class *)(intptr_t)bean_class;
    if (find_method_obj(c, "addPropertyChangeListener", 1, 0) != 0) f->bound = 1;
  }
}

static int64_t find_method_by_name(jc_class *cls, int64_t nameObj) {
  if (!cls || !nameObj) return 0;
  char *name = to_utf8(nameObj);
  return find_method_obj(cls, name, -1, 2);
}

void jc_pd_init_bean(int64_t o, int64_t name, int64_t bean_class) {
  pd_init_common(o, name, bean_class);
  bean_feature *f = fd_of(o);
  jc_class *c = (jc_class *)(intptr_t)bean_class;
  if (!c) return;
  char *pname = to_utf8(name);
  char gname[256], iname[256], sname[256];
  size_t cap = sizeof gname;
  snprintf(gname, cap, "get%c%s", pname[0] ? toupper((unsigned char)pname[0]) : 'X', pname[0] ? pname + 1 : "");
  snprintf(iname, cap, "is%c%s", pname[0] ? toupper((unsigned char)pname[0]) : 'X', pname[0] ? pname + 1 : "");
  snprintf(sname, cap, "set%c%s", pname[0] ? toupper((unsigned char)pname[0]) : 'X', pname[0] ? pname + 1 : "");
  int64_t rm = find_method_obj(c, gname, 0, 0);
  if (!rm) {
    int64_t im = find_method_obj(c, iname, 0, 0);
    if (im) rm = im;
  }
  int64_t wm = find_method_obj(c, sname, 1, 0);
  if (!rm && !wm) throw_exc("java/beans/IntrospectionException", "Method not found");
  f->read_m = rm;
  f->write_m = wm;
  pd_setup_type(f, rm, 0, 0);
  if (!rm) pd_setup_type(f, wm, 0, 0);
}

void jc_pd_init_names(int64_t o, int64_t name, int64_t bean_class, int64_t rname, int64_t wname) {
  pd_init_common(o, name, bean_class);
  bean_feature *f = fd_of(o);
  jc_class *c = (jc_class *)(intptr_t)bean_class;
  if (rname != 0) {
    f->read_m = find_method_by_name(c, rname);
    if (!f->read_m) throw_exc("java/beans/IntrospectionException", "Method not found");
  }
  if (wname != 0) {
    f->write_m = find_method_by_name(c, wname);
    if (!f->write_m) throw_exc("java/beans/IntrospectionException", "Method not found");
  }
  pd_setup_type(f, f->read_m, 0, 0);
  if (!f->read_m) pd_setup_type(f, f->write_m, 0, 0);
}

void jc_pd_init_methods(int64_t o, int64_t name, int64_t read_m, int64_t write_m) {
  bean_feature *f = fd_ensure(o);
  f->name = name;
  f->read_m = read_m;
  f->write_m = write_m;
  if (read_m) {
    f->bean_class = jc_member_class(read_m);
  } else if (write_m) {
    f->bean_class = jc_member_class(write_m);
  }
  pd_setup_type(f, read_m, 0, 0);
  if (!read_m) pd_setup_type(f, write_m, 0, 0);
}

int64_t jc_pd_getPropertyType(int64_t o) {
  bean_feature *f = fd_of(o);
  if (f->prop_type) return f->prop_type;
  return desc_type_of(f->read_m ? f->read_m : f->write_m);
}
int64_t jc_pd_getReadMethod(int64_t o) { return fd_of(o)->read_m; }
int64_t jc_pd_getWriteMethod(int64_t o) { return fd_of(o)->write_m; }
void jc_pd_setReadMethod(int64_t o, int64_t m) {
  bean_feature *f = fd_of(o);
  f->read_m = m;
  f->prop_type = 0;
  pd_setup_type(f, m, 0, 0);
}
void jc_pd_setWriteMethod(int64_t o, int64_t m) {
  bean_feature *f = fd_of(o);
  f->write_m = m;
  if (!f->read_m) {
    f->prop_type = 0;
    pd_setup_type(f, m, 0, 0);
  }
}
int32_t jc_pd_isBound(int64_t o) { return fd_of(o)->bound != 0; }
void jc_pd_setBound(int64_t o, int32_t v) { fd_of(o)->bound = v != 0; }
int32_t jc_pd_isConstrained(int64_t o) { return fd_of(o)->constrained != 0; }
void jc_pd_setConstrained(int64_t o, int32_t v) { fd_of(o)->constrained = v != 0; }
void jc_pd_setPropertyEditorClass(int64_t o, int64_t c) { fd_of(o)->editor_class = c; }
int64_t jc_pd_getPropertyEditorClass(int64_t o) { return fd_of(o)->editor_class; }
int64_t jc_pd_createPropertyEditor(int64_t o, int64_t bean) {
  bean_feature *f = fd_of(o);
  if (!f->editor_class) return 0;
  int64_t out = 0;
  if (!jc_reflect_new_instance_noarg((jc_class *)(intptr_t)f->editor_class, &out)) return 0;
  if (bean != 0 && f->read_m != 0) {
    int64_t args = new_object_array(0);
    int64_t v = invoke_method(f->read_m, bean, args);
    int64_t sm = find_method_obj(jc_class_of(out), "setValue", 1, 0);
    if (sm) {
      int64_t sa = new_object_array(1);
      array_set(sa, 0, v);
      invoke_method(sm, out, sa);
    }
  }
  return out;
}
int32_t jc_pd_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (other == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (jc_class_of(other) != k) return 0;
  bean_feature *a = fd_of(o), *b = fd_of(other);
  if (!obj_str_eq_obj(a->name, b->name)) return 0;
  if ((a->read_m == 0) != (b->read_m == 0) || (a->write_m == 0) != (b->write_m == 0)) return 0;
  if (a->read_m && strcmp(jc_member_name_c(a->read_m), jc_member_name_c(b->read_m)) != 0) return 0;
  if (a->write_m && strcmp(jc_member_name_c(a->write_m), jc_member_name_c(b->write_m)) != 0) return 0;
  return 1;
}
int32_t jc_pd_hashCode(int64_t o) {
  bean_feature *f = fd_of(o);
  int32_t h = f->name ? jc_str_hashCode(f->name) : 0;
  if (f->read_m) h ^= (int32_t)strlen(jc_member_name_c(f->read_m));
  if (f->write_m) h ^= (int32_t)strlen(jc_member_name_c(f->write_m)) << 1;
  return h;
}

void jc_ipd_init_bean(int64_t o, int64_t name, int64_t bean_class) {
  pd_init_common(o, name, bean_class);
  bean_feature *f = fd_of(o);
  f->indexed = 1;
  jc_class *c = (jc_class *)(intptr_t)bean_class;
  if (!c) return;
  char *pname = to_utf8(name);
  char gname[256], iname[256], sname[256];
  snprintf(gname, sizeof gname, "get%c%s", pname[0] ? toupper((unsigned char)pname[0]) : 'X', pname[0] ? pname + 1 : "");
  snprintf(iname, sizeof iname, "is%c%s", pname[0] ? toupper((unsigned char)pname[0]) : 'X', pname[0] ? pname + 1 : "");
  snprintf(sname, sizeof sname, "set%c%s", pname[0] ? toupper((unsigned char)pname[0]) : 'X', pname[0] ? pname + 1 : "");
  int64_t rm = find_method_obj(c, gname, 0, 0);
  if (!rm) rm = find_method_obj(c, iname, 0, 0);
  int64_t wm = find_method_obj(c, sname, 1, 0);
  int64_t irm = find_method_obj(c, gname, 1, 0);
  int64_t iwm = find_method_obj(c, sname, 2, 0);
  f->read_m = rm;
  f->write_m = wm;
  f->idx_read_m = irm;
  f->idx_write_m = iwm;
  pd_setup_type(f, rm, 0, 0);
  if (!rm) pd_setup_type(f, wm, 0, 0);
  pd_setup_type(f, irm, 1, 0);
  if (!irm) pd_setup_type(f, iwm, 1, 0);
  if (!rm && !wm && !irm && !iwm)
    throw_exc("java/beans/IntrospectionException", "Method not found");
}
void jc_ipd_init_names(int64_t o, int64_t name, int64_t bean_class, int64_t rname, int64_t wname, int64_t irname, int64_t iwname) {
  jc_pd_init_names(o, name, bean_class, rname, wname);
  bean_feature *f = fd_of(o);
  f->indexed = 1;
  jc_class *c = (jc_class *)(intptr_t)bean_class;
  if (irname) f->idx_read_m = find_method_by_name(c, irname);
  if (iwname) f->idx_write_m = find_method_by_name(c, iwname);
  pd_setup_type(f, f->idx_read_m, 1, 0);
  if (!f->idx_read_m) pd_setup_type(f, f->idx_write_m, 1, 0);
}
void jc_ipd_init_methods(int64_t o, int64_t name, int64_t read_m, int64_t write_m, int64_t iread, int64_t iwrite) {
  jc_pd_init_methods(o, name, read_m, write_m);
  bean_feature *f = fd_of(o);
  f->indexed = 1;
  f->idx_read_m = iread;
  f->idx_write_m = iwrite;
  pd_setup_type(f, iread, 1, 0);
  if (!iread) pd_setup_type(f, iwrite, 1, 0);
}
int64_t jc_ipd_getIndexedReadMethod(int64_t o) { return fd_of(o)->idx_read_m; }
void jc_ipd_setIndexedReadMethod(int64_t o, int64_t m) {
  bean_feature *f = fd_of(o);
  f->idx_read_m = m;
  f->idx_prop_type = 0;
  pd_setup_type(f, m, 1, 0);
}
int64_t jc_ipd_getIndexedWriteMethod(int64_t o) { return fd_of(o)->idx_write_m; }
void jc_ipd_setIndexedWriteMethod(int64_t o, int64_t m) {
  bean_feature *f = fd_of(o);
  f->idx_write_m = m;
  if (!f->idx_read_m) {
    f->idx_prop_type = 0;
    pd_setup_type(f, m, 1, 0);
  }
}
int64_t jc_ipd_getIndexedPropertyType(int64_t o) {
  bean_feature *f = fd_of(o);
  if (f->idx_prop_type) return f->idx_prop_type;
  if (f->idx_read_m) return desc_type_of(f->idx_read_m);
  return 0;
}
int32_t jc_ipd_equals(int64_t o, int64_t other) {
  if (!jc_pd_equals(o, other)) return 0;
  bean_feature *a = fd_of(o), *b = fd_of(other);
  if ((a->idx_read_m == 0) != (b->idx_read_m == 0) || (a->idx_write_m == 0) != (b->idx_write_m == 0)) return 0;
  if (a->idx_read_m && strcmp(jc_member_name_c(a->idx_read_m), jc_member_name_c(b->idx_read_m)) != 0) return 0;
  if (a->idx_write_m && strcmp(jc_member_name_c(a->idx_write_m), jc_member_name_c(b->idx_write_m)) != 0) return 0;
  return 1;
}
int32_t jc_ipd_hashCode(int64_t o) {
  bean_feature *f = fd_of(o);
  int32_t h = jc_pd_hashCode(o);
  if (f->idx_read_m) h ^= (int32_t)strlen(jc_member_name_c(f->idx_read_m)) << 2;
  if (f->idx_write_m) h ^= (int32_t)strlen(jc_member_name_c(f->idx_write_m)) << 3;
  return h;
}

/* MethodDescriptor / ParameterDescriptor */
void jc_md_init(int64_t o, int64_t method) {
  bean_feature *f = fd_ensure(o);
  f->method_m = method;
  if (method) {
    const char *n = jc_member_name_c(method);
    f->name = str_cstr(n);
    f->display_name = f->name;
    f->short_desc = f->name;
  }
}
void jc_md_init_params(int64_t o, int64_t method, int64_t params) {
  jc_md_init(o, method);
  fd_of(o)->param_descs = params;
}
int64_t jc_md_getMethod(int64_t o) { return fd_of(o)->method_m; }
int64_t jc_md_getParameterDescriptors(int64_t o) {
  bean_feature *f = fd_of(o);
  if (f->param_descs) return f->param_descs;
  int32_t n = f->method_m ? desc_param_count(jc_member_desc_c(f->method_m)) : 0;
  int64_t arr = new_array_ref("[Ljava/beans/ParameterDescriptor;", n);
  for (int32_t i = 0; i < n; i++) {
    int64_t p = new_obj("java/beans/ParameterDescriptor");
    fd_ensure(p);
    array_set(arr, i, p);
  }
  f->param_descs = arr;
  return arr;
}

/* EventSetDescriptor */
static int64_t default_listener_methods(jc_class *listener) {
  int64_t list = new_list();
  if (listener == NULL) return new_array_ref("[Ljava/lang/reflect/Method;", 0);
  for (jc_class *c = listener; c != NULL; c = c->super) {
    if (strcmp(c->name, "java/lang/Object") == 0) break;
    int64_t arr = jc_reflect_getDeclaredMethods((int64_t)(intptr_t)c);
    int32_t n = array_len(arr);
    for (int32_t i = 0; i < n; i++) {
      int64_t m = array_get(arr, i);
      int32_t mods = jc_reflect_member_modifiers(m);
      if (!(mods & 0x0001)) continue;
      if (strcmp(jc_member_name_c(m), "<init>") == 0) continue;
      jc_list_add(list, m);
    }
  }
  /* Built-in listener interfaces have no compiled method tables. */
  if (jc_list_size(list) == 0) {
    const char *ln = listener->name;
    const char *mname = NULL;
    const char *cname = NULL;
    if (strcmp(ln, "java/beans/PropertyChangeListener") == 0) {
      cname = "java/beans/PropertyChangeListener";
      mname = "propertyChange";
    } else if (strcmp(ln, "java/beans/VetoableChangeListener") == 0) {
      cname = "java/beans/VetoableChangeListener";
      mname = "vetoableChange";
    } else if (strcmp(ln, "java/beans/ExceptionListener") == 0) {
      cname = "java/beans/ExceptionListener";
      mname = "exceptionThrown";
    }
    if (cname && mname) {
      int64_t cls = (int64_t)(intptr_t)jc_class_for_name(cname);
      const char *desc = strcmp(mname, "exceptionThrown") == 0
                             ? "(Ljava/lang/Exception;)V"
                             : "(Ljava/beans/PropertyChangeEvent;)V";
      int64_t m = jc_reflect_synthetic_method(cls, mname, desc, NULL, 0x0001, 2);
      if (m) jc_list_add(list, m);
    }
  }
  /* convert list to Method[] */
  jc_list *l = (jc_list *)(intptr_t)list;
  int64_t arr = new_array_ref("[Ljava/lang/reflect/Method;", l->size);
  for (int32_t i = 0; i < l->size; i++) array_set(arr, i, l->elems[i]);
  return arr;
}

static void esd_common(int64_t o, int64_t name, int64_t listener_type,
                       int64_t add, int64_t remove, int64_t get) {
  bean_feature *f = fd_ensure(o);
  f->name = name;
  f->display_name = name;
  f->short_desc = name;
  f->listener_type = listener_type;
  f->add_m = add;
  f->remove_m = remove;
  f->get_m = get;
  f->in_default = 1;
  f->listener_methods = default_listener_methods((jc_class *)(intptr_t)listener_type);
}
void jc_esd_init4(int64_t o, int64_t cls, int64_t name, int64_t listener_type, int64_t listener_method) {
  jc_class *c = (jc_class *)(intptr_t)cls;
  char *ln = to_utf8(class_name_obj((jc_class *)(intptr_t)listener_type));
  char *base = strrchr(ln, '.');
  base = base ? base + 1 : ln;
  char addm[300], remm[300];
  snprintf(addm, sizeof addm, "add%s", base);
  snprintf(remm, sizeof remm, "remove%s", base);
  int64_t add_m = find_method_obj(c, addm, 1, 0);
  int64_t rem_m = find_method_obj(c, remm, 1, 0);
  if (!add_m || !rem_m) throw_exc("java/beans/IntrospectionException", "Listener method not found");
  esd_common(o, name, listener_type, add_m, rem_m, 0);
  if (listener_method != 0) {
    int64_t m = find_method_by_name((jc_class *)(intptr_t)listener_type, listener_method);
    if (!m) throw_exc("java/beans/IntrospectionException", "Listener method not found");
    int64_t arr = new_array_ref("[Ljava/lang/reflect/Method;", 1);
    array_set(arr, 0, m);
    fd_of(o)->listener_methods = arr;
  }
}
void jc_esd_init6(int64_t o, int64_t cls, int64_t name, int64_t listener_type,
                  int64_t listener_method_names, int64_t add_name, int64_t remove_name) {
  jc_class *c = (jc_class *)(intptr_t)cls;
  int64_t add_m = find_method_by_name(c, add_name);
  int64_t rem_m = find_method_by_name(c, remove_name);
  if (!add_m || !rem_m) throw_exc("java/beans/IntrospectionException", "Listener method not found");
  esd_common(o, name, listener_type, add_m, rem_m, 0);
  bean_feature *f = fd_of(o);
  if (listener_method_names != 0) {
    int32_t n = array_len(listener_method_names);
    int64_t arr = new_array_ref("[Ljava/lang/reflect/Method;", n);
    for (int32_t i = 0; i < n; i++) {
      int64_t nm = array_get(listener_method_names, i);
      int64_t m = find_method_by_name((jc_class *)(intptr_t)listener_type, nm);
      if (!m) throw_exc("java/beans/IntrospectionException", "Listener method not found");
      array_set(arr, i, m);
    }
    f->listener_methods = arr;
  }
}
void jc_esd_init7(int64_t o, int64_t cls, int64_t name, int64_t listener_type,
                  int64_t listener_method_names, int64_t add_name, int64_t remove_name, int64_t get_name) {
  jc_esd_init6(o, cls, name, listener_type, listener_method_names, add_name, remove_name);
  bean_feature *f = fd_of(o);
  if (get_name != 0) f->get_m = find_method_by_name((jc_class *)(intptr_t)cls, get_name);
}
void jc_esd_init5(int64_t o, int64_t name, int64_t listener_type, int64_t methods,
                  int64_t add_m, int64_t remove_m) {
  bean_feature *f = fd_ensure(o);
  f->name = name;
  f->display_name = name;
  f->short_desc = name;
  f->listener_type = listener_type;
  f->add_m = add_m;
  f->remove_m = remove_m;
  f->listener_methods = methods;
  f->in_default = 1;
}
void jc_esd_init6m(int64_t o, int64_t name, int64_t listener_type, int64_t methods,
                   int64_t add_m, int64_t remove_m, int64_t get_m) {
  jc_esd_init5(o, name, listener_type, methods, add_m, remove_m);
  fd_of(o)->get_m = get_m;
}
void jc_esd_init_md(int64_t o, int64_t name, int64_t listener_type, int64_t mds,
                    int64_t add_m, int64_t remove_m) {
  bean_feature *f = fd_ensure(o);
  f->name = name;
  f->display_name = name;
  f->short_desc = name;
  f->listener_type = listener_type;
  f->add_m = add_m;
  f->remove_m = remove_m;
  f->in_default = 1;
  int32_t n = array_len(mds);
  int64_t arr = new_array_ref("[Ljava/lang/reflect/Method;", n);
  for (int32_t i = 0; i < n; i++) {
    int64_t md = array_get(mds, i);
    array_set(arr, i, md ? fd_of(md)->method_m : 0);
  }
  f->listener_methods = arr;
}
int64_t jc_esd_getListenerType(int64_t o) { return fd_of(o)->listener_type; }
int64_t jc_esd_getListenerMethods(int64_t o) {
  bean_feature *f = fd_of(o);
  if (f->listener_methods) return f->listener_methods;
  f->listener_methods = default_listener_methods((jc_class *)(intptr_t)f->listener_type);
  return f->listener_methods;
}
int64_t jc_esd_getListenerMethodDescriptors(int64_t o) {
  int64_t ms = jc_esd_getListenerMethods(o);
  int32_t n = array_len(ms);
  int64_t arr = new_array_ref("[Ljava/beans/MethodDescriptor;", n);
  for (int32_t i = 0; i < n; i++) {
    int64_t md = new_obj("java/beans/MethodDescriptor");
    jc_md_init(md, array_get(ms, i));
    array_set(arr, i, md);
  }
  return arr;
}
int64_t jc_esd_getAddListenerMethod(int64_t o) { return fd_of(o)->add_m; }
int64_t jc_esd_getRemoveListenerMethod(int64_t o) { return fd_of(o)->remove_m; }
int64_t jc_esd_getGetListenerMethod(int64_t o) { return fd_of(o)->get_m; }
void jc_esd_setUnicast(int64_t o, int32_t v) { fd_of(o)->unicast = v != 0; }
int32_t jc_esd_isUnicast(int64_t o) { return fd_of(o)->unicast != 0; }
void jc_esd_setInDefaultEventSet(int64_t o, int32_t v) { fd_of(o)->in_default = v != 0; }
int32_t jc_esd_isInDefaultEventSet(int64_t o) { return fd_of(o)->in_default != 0; }

/* BeanInfo defaults and GenericBeanInfo */
typedef struct bean_info_state {
  int64_t bean_desc;
  int64_t prop_descs;
  int64_t event_descs;
  int64_t method_descs;
  int64_t additional;
  int32_t def_prop, def_event;
} bean_info_state;

void jc_bi_default_init(int64_t o) { (void)o; }
int64_t jc_bi_default_nil(int64_t o, int64_t arg) { (void)o; (void)arg; return 0; }
int64_t jc_bi_default_nil0(int64_t o) { (void)o; return 0; }
int32_t jc_bi_default_neg1(int64_t o) { (void)o; return -1; }

static bean_info_state *bi_of(int64_t o) {
  bean_info_state *s = (bean_info_state *)state_of(o);
  if (!s) jc_throw_null();
  return s;
}
int64_t jc_bi_getBeanDescriptor(int64_t o) { return bi_of(o)->bean_desc; }
int64_t jc_bi_getPropertyDescriptors(int64_t o) { return bi_of(o)->prop_descs; }
int32_t jc_bi_getDefaultPropertyIndex(int64_t o) { return bi_of(o)->def_prop; }
int64_t jc_bi_getEventSetDescriptors(int64_t o) { return bi_of(o)->event_descs; }
int32_t jc_bi_getDefaultEventIndex(int64_t o) { return bi_of(o)->def_event; }
int64_t jc_bi_getMethodDescriptors(int64_t o) { return bi_of(o)->method_descs; }
int64_t jc_bi_getAdditionalBeanInfo(int64_t o) { return bi_of(o)->additional; }
int64_t jc_bi_getIcon(int64_t o, int32_t kind) { (void)o; (void)kind; return 0; }

static int64_t make_bean_info(void) {
  int64_t o = new_obj("java/beans/GenericBeanInfo");
  bean_info_state *s = (bean_info_state *)ensure_state(o, sizeof(*s));
  s->def_prop = -1;
  s->def_event = -1;
  return o;
}

/* introspector helpers */
static int is_getter_name(const char *n, const char *prefix) {
  size_t pl = strlen(prefix);
  if (strncmp(n, prefix, pl) != 0) return 0;
  return n[pl] != 0;
}

static int64_t decap_str(const char *s) {
  char buf[512];
  size_t n = strlen(s);
  if (n >= sizeof buf) n = sizeof buf - 1;
  memcpy(buf, s, n);
  buf[n] = 0;
  if (n > 1 && isupper((unsigned char)buf[0]) && isupper((unsigned char)buf[1])) {
    return str_cstr(buf);
  }
  if (n > 0) buf[0] = (char)tolower((unsigned char)buf[0]);
  return str_cstr(buf);
}

int64_t jc_intro_decapitalize(int64_t s) {
  if (s == 0) jc_throw_null();
  char *u = to_utf8(s);
  return decap_str(u);
}

/* cache */
typedef struct bean_cache_entry {
  jc_class *cls;
  jc_class *stop;
  int32_t mode;
  int64_t info;
} bean_cache_entry;
static bean_cache_entry *g_bi_cache;
static int32_t g_bi_cache_n, g_bi_cache_cap;
static int64_t g_search_path;

int64_t jc_intro_getSearchPath(void) {
  if (g_search_path == 0) {
    int64_t arr = new_array_ref("[Ljava/lang/String;", 1);
    array_set(arr, 0, str_cstr("sun.beans.editors"));
    g_search_path = arr;
  }
  return g_search_path;
}
void jc_intro_setSearchPath(int64_t arr) { g_search_path = arr; }
void jc_intro_flushCaches(void) { g_bi_cache_n = 0; }
void jc_intro_flushFromCaches(int64_t cls) {
  for (int32_t i = 0; i < g_bi_cache_n;) {
    if ((int64_t)(intptr_t)g_bi_cache[i].cls == cls) {
      for (int32_t j = i + 1; j < g_bi_cache_n; j++) g_bi_cache[j - 1] = g_bi_cache[j];
      g_bi_cache_n--;
    } else i++;
  }
}

static int prop_cmp(const void *a, const void *b) {
  int64_t pa = *(const int64_t *)a, pb = *(const int64_t *)b;
  const char *na = jc_member_name_c(jc_reflect_member_type(pa)); /* unused */
  (void)na; (void)pb;
  (void)pa;
  return 0;
}

/* forward */
static int64_t make_pd_for(jc_class *bean, const char *pname, int64_t rm, int64_t wm,
                           int64_t irm, int64_t iwm, int32_t indexed) {
  int64_t o = new_obj(indexed ? "java/beans/IndexedPropertyDescriptor" : "java/beans/PropertyDescriptor");
  bean_feature *f = fd_ensure(o);
  f->name = str_cstr(pname);
  f->display_name = f->name;
  f->short_desc = f->name;
  f->bean_class = (int64_t)(intptr_t)bean;
  f->read_m = rm;
  f->write_m = wm;
  f->idx_read_m = irm;
  f->idx_write_m = iwm;
  f->indexed = indexed;
  pd_setup_type(f, rm, 0, 0);
  if (!rm) pd_setup_type(f, wm, 0, 0);
  if (indexed) {
    pd_setup_type(f, irm, 1, 0);
    if (!irm) pd_setup_type(f, iwm, 1, 0);
  }
  return o;
}

static int pd_name_cmp(const void *a, const void *b) {
  int64_t pa = *(const int64_t *)a, pb = *(const int64_t *)b;
  bean_feature *fa = fd_of(pa), *fb = fd_of(pb);
  char *na = fa && fa->name ? to_utf8(fa->name) : dup_c("");
  char *nb = fb && fb->name ? to_utf8(fb->name) : dup_c("");
  return strcmp(na, nb);
}

/* Build default PropertyDescriptor[] from compiled methods. */
static int64_t build_default_properties(jc_class *bean, jc_class *stop) {
  enum { MAXP = 256 };
  typedef struct { char name[128]; int64_t rm, wm, irm, iwm; } propacc;
  propacc props[MAXP];
  int32_t nprop = 0;
  for (jc_class *c = bean; c != NULL; c = c->super) {
    if (stop != NULL && c == stop) break;
    if (strcmp(c->name, "java/lang/Object") == 0) break;
    int64_t arr = jc_reflect_getDeclaredMethods((int64_t)(intptr_t)c);
    int32_t n = array_len(arr);
    for (int32_t i = 0; i < n; i++) {
      int64_t m = array_get(arr, i);
      const char *mn = jc_member_name_c(m);
      int32_t mods = jc_reflect_member_modifiers(m);
      if (!(mods & 0x0001) || (mods & 0x0008)) continue;
      int32_t pc = desc_param_count(jc_member_desc_c(m));
      char kind = desc_return_kind(jc_member_desc_c(m));
      const char *rest = NULL;
      int pkind = 0; /* 0 get, 1 is, 2 set, 3 indexed get, 4 indexed set */
      if (pc == 0 && strncmp(mn, "get", 3) == 0 && mn[3]) { rest = mn + 3; pkind = 0; if (kind == 'V') continue; }
      else if (pc == 0 && strncmp(mn, "is", 2) == 0 && mn[2] && (kind == 'Z')) { rest = mn + 2; pkind = 1; }
      else if (pc == 1 && strncmp(mn, "set", 3) == 0 && mn[3]) { rest = mn + 3; pkind = 2; }
      else if (pc == 1 && strncmp(mn, "get", 3) == 0 && mn[3] && kind != 'V') { rest = mn + 3; pkind = 3; }
      else if (pc == 2 && strncmp(mn, "set", 3) == 0 && mn[3]) { rest = mn + 3; pkind = 4; }
      else continue;
      int64_t nameo = decap_str(rest);
      char *pn = to_utf8(nameo);
      int32_t idx = -1;
      for (int32_t j = 0; j < nprop; j++) if (strcmp(props[j].name, pn) == 0) { idx = j; break; }
      if (idx < 0) {
        if (nprop >= MAXP) continue;
        idx = nprop++;
        memset(&props[idx], 0, sizeof(props[idx]));
        snprintf(props[idx].name, sizeof(props[idx].name), "%s", pn);
      }
      if (pkind == 0) {
        if (!props[idx].rm || (props[idx].rm && strncmp(jc_member_name_c(props[idx].rm), "is", 2) == 0))
          props[idx].rm = m;
      } else if (pkind == 1) {
        if (!props[idx].rm) props[idx].rm = m;
      } else if (pkind == 2) {
        if (!props[idx].wm) props[idx].wm = m;
      } else if (pkind == 3) {
        props[idx].irm = m;
      } else if (pkind == 4) {
        props[idx].iwm = m;
      }
    }
  }
  int64_t *pdarr = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(nprop + 4));
  int32_t count = 0;
  for (int32_t i = 0; i < nprop; i++) {
    if (!props[i].rm && !props[i].wm && !props[i].irm && !props[i].iwm) continue;
    int32_t indexed = (!props[i].rm && !props[i].wm) && (props[i].irm || props[i].iwm);
    pdarr[count++] = make_pd_for(bean, props[i].name, props[i].rm, props[i].wm,
                                 indexed ? props[i].irm : 0, indexed ? props[i].iwm : 0, indexed);
  }
  int64_t objcls = (int64_t)(intptr_t)jc_class_for_name("java/lang/Object");
  int64_t getclass_m = jc_reflect_synthetic_method(objcls, "getClass",
      "()Ljava/lang/Class;", (void *)jc_obj_class, 0x0001 | 0x0010, 1);
  if (getclass_m) pdarr[count++] = make_pd_for(bean, "class", getclass_m, 0, 0, 0, 0);
  qsort(pdarr, (size_t)count, sizeof(int64_t), pd_name_cmp);
  int64_t arr = new_array_ref("[Ljava/beans/PropertyDescriptor;", count);
  for (int32_t i = 0; i < count; i++) array_set(arr, i, pdarr[i]);
  return arr;
}

/* Build default EventSetDescriptor[] from add/remove listener methods. */
static int64_t build_default_events(jc_class *bean, jc_class *stop) {
  enum { MAXE = 64 };
  typedef struct { char name[128]; int64_t ltype, add, rem, get; } evacc;
  evacc evs[MAXE];
  int32_t nev = 0;
  for (jc_class *c = bean; c != NULL; c = c->super) {
    if (stop != NULL && c == stop) break;
    if (strcmp(c->name, "java/lang/Object") == 0) break;
    int64_t arr = jc_reflect_getDeclaredMethods((int64_t)(intptr_t)c);
    int32_t n = array_len(arr);
    for (int32_t i = 0; i < n; i++) {
      int64_t m = array_get(arr, i);
      const char *mn = jc_member_name_c(m);
      int32_t mods = jc_reflect_member_modifiers(m);
      if (!(mods & 0x0001) || (mods & 0x0008)) continue;
      if (desc_param_count(jc_member_desc_c(m)) != 1) continue;
      int pkind = 0;
      const char *rest = NULL;
      if (strncmp(mn, "add", 3) == 0 && mn[3]) { rest = mn + 3; pkind = 0; }
      else if (strncmp(mn, "remove", 6) == 0 && mn[6]) { rest = mn + 6; pkind = 1; }
      else continue;
      int64_t params = jc_reflect_member_params(m);
      if (array_len(params) != 1) continue;
      int64_t ltype = array_get(params, 0);
      if (ltype == 0) continue;
      char base[128];
      snprintf(base, sizeof base, "%s", rest);
      size_t bl = strlen(base);
      if (bl > 8 && strcmp(base + bl - 8, "Listener") == 0) base[bl - 8] = 0;
      int64_t nameo = decap_str(base);
      char *en = to_utf8(nameo);
      int32_t idx = -1;
      for (int32_t j = 0; j < nev; j++) if (strcmp(evs[j].name, en) == 0) { idx = j; break; }
      if (idx < 0) {
        if (nev >= MAXE) continue;
        idx = nev++;
        memset(&evs[idx], 0, sizeof(evs[idx]));
        snprintf(evs[idx].name, sizeof(evs[idx].name), "%s", en);
        evs[idx].ltype = ltype;
      }
      if (pkind == 0) evs[idx].add = m; else evs[idx].rem = m;
    }
  }
  int64_t *edarr = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(nev > 0 ? nev : 1));
  int32_t count = 0;
  for (int32_t i = 0; i < nev; i++) {
    if (!evs[i].add || !evs[i].rem) continue;
    int64_t o = new_obj("java/beans/EventSetDescriptor");
    esd_common(o, str_cstr(evs[i].name), evs[i].ltype, evs[i].add, evs[i].rem, evs[i].get);
    edarr[count++] = o;
  }
  int64_t arr = new_array_ref("[Ljava/beans/EventSetDescriptor;", count);
  for (int32_t i = 0; i < count; i++) array_set(arr, i, edarr[i]);
  return arr;
}

static int md_name_cmp(const void *a, const void *b) {
  int64_t ma = *(const int64_t *)a, mb = *(const int64_t *)b;
  const char *na = jc_member_name_c(ma), *nb = jc_member_name_c(mb);
  int c = strcmp(na, nb);
  if (c) return c;
  return desc_param_count(jc_member_desc_c(ma)) - desc_param_count(jc_member_desc_c(mb));
}

static int64_t build_default_methods(jc_class *bean, jc_class *stop) {
  enum { MAXM = 512 };
  int64_t ms[MAXM];
  int32_t nm = 0;
  for (jc_class *c = bean; c != NULL; c = c->super) {
    if (stop != NULL && c == stop) break;
    int64_t arr = jc_reflect_getDeclaredMethods((int64_t)(intptr_t)c);
    int32_t n = array_len(arr);
    for (int32_t i = 0; i < n; i++) {
      int64_t m = array_get(arr, i);
      int32_t mods = jc_reflect_member_modifiers(m);
      if (!(mods & 0x0001)) continue;
      const char *mn = jc_member_name_c(m);
      if (strcmp(mn, "<init>") == 0) continue;
      int32_t dup = 0;
      for (int32_t j = 0; j < nm; j++) {
        if (strcmp(jc_member_name_c(ms[j]), mn) == 0 &&
            desc_param_count(jc_member_desc_c(ms[j])) == desc_param_count(jc_member_desc_c(m))) { dup = 1; break; }
      }
      if (!dup && nm < MAXM) ms[nm++] = m;
    }
  }
  if (stop == NULL || stop != jc_class_for_name("java/lang/Object")) {
    int64_t objcls = (int64_t)(intptr_t)jc_class_for_name("java/lang/Object");
    struct { const char *name, *desc; void *fn; } oms[] = {
      {"getClass", "()Ljava/lang/Class;", (void *)jc_obj_class},
      {"hashCode", "()I", (void *)jc_obj_hashCode},
      {"equals", "(Ljava/lang/Object;)Z", (void *)jc_obj_equals},
      {"toString", "()Ljava/lang/String;", (void *)jc_obj_toString},
      {"wait", "()V", NULL},
      {"wait", "(J)V", NULL},
      {"wait", "(JI)V", NULL},
      {"notify", "()V", NULL},
      {"notifyAll", "()V", NULL},
    };
    for (size_t oi = 0; oi < sizeof(oms) / sizeof(oms[0]); oi++) {
      int32_t dup = 0;
      for (int32_t j = 0; j < nm; j++) {
        if (strcmp(jc_member_name_c(ms[j]), oms[oi].name) == 0 &&
            desc_param_count(jc_member_desc_c(ms[j])) == desc_param_count(oms[oi].desc)) { dup = 1; break; }
      }
      if (dup || nm >= MAXM) continue;
      ms[nm++] = jc_reflect_synthetic_method(objcls, oms[oi].name, oms[oi].desc,
                                             oms[oi].fn, 0x0001, 1);
    }
  }
  qsort(ms, (size_t)nm, sizeof(int64_t), md_name_cmp);
  int64_t arr = new_array_ref("[Ljava/beans/MethodDescriptor;", nm);
  for (int32_t i = 0; i < nm; i++) {
    int64_t md = new_obj("java/beans/MethodDescriptor");
    jc_md_init(md, ms[i]);
    array_set(arr, i, md);
  }
  return arr;
}

static int64_t make_default_beaninfo(jc_class *bean, jc_class *stop, int mode) {
  (void)mode;
  int64_t bi = make_bean_info();
  bean_info_state *st = bi_of(bi);
  int64_t bd = new_obj("java/beans/BeanDescriptor");
  bean_feature *bf = fd_ensure(bd);
  char *cn = to_utf8(class_name_obj(bean));
  for (char *p = cn; *p; p++) if (*p == '/') *p = '.';
  bf->name = str_cstr(cn);
  bf->display_name = bf->name;
  bf->short_desc = bf->name;
  bf->bean_class = (int64_t)(intptr_t)bean;
  st->bean_desc = bd;
  st->prop_descs = build_default_properties(bean, stop);
  st->event_descs = build_default_events(bean, stop);
  st->method_descs = build_default_methods(bean, stop);
  st->def_prop = -1;
  st->def_event = -1;
  /* If the bean has a propertyChange event set, all its properties are bound. */
  int32_t has_pc = 0;
  int32_t ne = array_len(st->event_descs);
  for (int32_t i = 0; i < ne; i++) {
    int64_t ed = array_get(st->event_descs, i);
    if (ed && fd_of(ed) && fd_of(ed)->name && obj_str_eq(fd_of(ed)->name, "propertyChange")) has_pc = 1;
  }
  if (has_pc) {
    int32_t np = array_len(st->prop_descs);
    for (int32_t i = 0; i < np; i++) {
      int64_t pd = array_get(st->prop_descs, i);
      if (pd && !obj_str_eq(fd_of(pd)->name, "class")) fd_of(pd)->bound = 1;
    }
  }
  return bi;
}

static int64_t find_explicit_beaninfo(jc_class *bean) {
  if (!bean || !bean->name) return 0;
  char buf[512];
  snprintf(buf, sizeof buf, "%sBeanInfo", bean->name);
  jc_class *bi_cls = jc_class_for_name(buf);
  if (bi_cls == NULL) return 0;
  int64_t out = 0;
  if (!jc_reflect_new_instance_noarg(bi_cls, &out)) return 0;
  return out;
}

static int64_t call_bi_method(int64_t bi, const char *name, int32_t argc, int64_t *args, int32_t *ok) {
  *ok = 0;
  int64_t out = 0;
  if (jc_reflect_try_invoke(bi, name, argc, args, &out)) {
    *ok = 1;
    return out;
  }
  /* If the instance is one of our runtime builtins, fall back to direct state. */
  jc_class *k = jc_class_of(bi);
  if (strcmp(k->name, "java/beans/GenericBeanInfo") == 0) {
    bean_info_state *s = bi_of(bi);
    *ok = 1;
    if (strcmp(name, "getBeanDescriptor") == 0) return s->bean_desc;
    if (strcmp(name, "getPropertyDescriptors") == 0) return s->prop_descs;
    if (strcmp(name, "getEventSetDescriptors") == 0) return s->event_descs;
    if (strcmp(name, "getMethodDescriptors") == 0) return s->method_descs;
    if (strcmp(name, "getAdditionalBeanInfo") == 0) return s->additional;
    if (strcmp(name, "getDefaultPropertyIndex") == 0) return (int64_t)s->def_prop;
    if (strcmp(name, "getDefaultEventIndex") == 0) return (int64_t)s->def_event;
    if (strcmp(name, "getIcon") == 0) return 0;
  }
  if (strcmp(k->name, "java/beans/SimpleBeanInfo") == 0) {
    *ok = 1;
    if (strcmp(name, "getDefaultPropertyIndex") == 0 || strcmp(name, "getDefaultEventIndex") == 0)
      return -1;
    return 0;
  }
  return 0;
}

static int64_t get_bean_info_impl_uncached(jc_class *bean, jc_class *stop, int mode);
static int64_t get_bean_info_impl(jc_class *bean, jc_class *stop, int mode) {
  if (bean == NULL) throw_exc("java/lang/NullPointerException", "beanClass");
  for (int32_t i = 0; i < g_bi_cache_n; i++) {
    if (g_bi_cache[i].cls == bean && g_bi_cache[i].stop == stop && g_bi_cache[i].mode == mode)
      return g_bi_cache[i].info;
  }
  int64_t info = 0;
  if (mode > 1) {
    /* Ignore implicit beaninfo: build default directly. */
    info = make_default_beaninfo(bean, stop, mode);
  } else {
    info = get_bean_info_impl_uncached(bean, stop, mode);
  }
  if (g_bi_cache_n == g_bi_cache_cap) {
    int32_t nc = g_bi_cache_cap ? g_bi_cache_cap * 2 : 8;
    bean_cache_entry *ne = (bean_cache_entry *)GC_MALLOC(sizeof(bean_cache_entry) * (size_t)nc);
    if (g_bi_cache_n > 0) memcpy(ne, g_bi_cache, sizeof(bean_cache_entry) * (size_t)g_bi_cache_n);
    g_bi_cache = ne;
    g_bi_cache_cap = nc;
  }
  g_bi_cache[g_bi_cache_n].cls = bean;
  g_bi_cache[g_bi_cache_n].stop = stop;
  g_bi_cache[g_bi_cache_n].mode = mode;
  g_bi_cache[g_bi_cache_n].info = info;
  g_bi_cache_n++;
  return info;
}

static int64_t get_bean_info_impl_uncached(jc_class *bean, jc_class *stop, int mode) {
  if (mode == 1) { /* USE_ALL_BEANINFO */ }
  int64_t explicit = find_explicit_beaninfo(bean);
  if (explicit == 0) return make_default_beaninfo(bean, stop, mode);
  int64_t base = make_default_beaninfo(bean, stop, mode);
  bean_info_state *bs = bi_of(base);
  int ok = 0;
  int64_t v = call_bi_method(explicit, "getBeanDescriptor", 0, NULL, &ok);
  if (ok && v != 0) bs->bean_desc = v;
  v = call_bi_method(explicit, "getPropertyDescriptors", 0, NULL, &ok);
  if (ok && v != 0) {
    bs->prop_descs = v;
    int32_t np = array_len(v);
    for (int32_t i = 0; i < np; i++) {
      int64_t pd = array_get(v, i);
      if (pd && fd_of(pd)->name == 0) {
        /* leave user-provided descriptor untouched */
      }
    }
  }
  v = call_bi_method(explicit, "getEventSetDescriptors", 0, NULL, &ok);
  if (ok && v != 0) bs->event_descs = v;
  v = call_bi_method(explicit, "getMethodDescriptors", 0, NULL, &ok);
  if (ok && v != 0) bs->method_descs = v;
  v = call_bi_method(explicit, "getAdditionalBeanInfo", 0, NULL, &ok);
  if (ok && v != 0) bs->additional = v;
  v = call_bi_method(explicit, "getDefaultPropertyIndex", 0, NULL, &ok);
  if (ok) bs->def_prop = (int32_t)v;
  v = call_bi_method(explicit, "getDefaultEventIndex", 0, NULL, &ok);
  if (ok) bs->def_event = (int32_t)v;
  return base;
}

int64_t jc_intro_getBeanInfo(int64_t cls) {
  return get_bean_info_impl((jc_class *)(intptr_t)cls, NULL, 1);
}
int64_t jc_intro_getBeanInfo_mode(int64_t cls, int32_t mode) {
  return get_bean_info_impl((jc_class *)(intptr_t)cls, NULL, mode);
}
int64_t jc_intro_getBeanInfo_stop(int64_t cls, int64_t stop) {
  return get_bean_info_impl((jc_class *)(intptr_t)cls, (jc_class *)(intptr_t)stop, 1);
}
int64_t jc_intro_getBeanInfo_stop_mode(int64_t cls, int64_t stop, int32_t mode) {
  return get_bean_info_impl((jc_class *)(intptr_t)cls, (jc_class *)(intptr_t)stop, mode);
}

/* --------------------------------------------------------- PropertyEditor */

typedef struct bean_editor {
  int64_t source;
  int64_t value;
  bean_support listeners;
} bean_editor;

static bean_editor *editor_of(int64_t o) {
  bean_editor *e = (bean_editor *)state_of(o);
  if (!e) {
    jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "editor");
  }
  return e;
}
static bean_editor *editor_ensure(int64_t o) {
  bean_editor *e = (bean_editor *)ensure_state(o, sizeof(bean_editor));
  if (e->listeners.source == 0) e->listeners.source = o;
  return e;
}

void jc_pes_init(int64_t o) { (void)editor_ensure(o); }
void jc_pes_init_source(int64_t o, int64_t source) {
  bean_editor *e = editor_ensure(o);
  e->source = source;
  e->listeners.source = source;
}
int64_t jc_pes_getSource(int64_t o) { return editor_of(o)->source; }
void jc_pes_setSource(int64_t o, int64_t v) { editor_of(o)->source = v; }
void jc_pes_firePropertyChange(int64_t o);
void jc_pes_setValue(int64_t o, int64_t v) {
  bean_editor *e = editor_ensure(o);
  e->value = v;
  jc_pes_firePropertyChange(o);
}
int64_t jc_pes_getValue(int64_t o) { return editor_of(o)->value; }
int32_t jc_pes_isPaintable(int64_t o) { (void)o; return 0; }
void jc_pes_paintValue(int64_t o, int64_t g, int64_t r) { (void)o; (void)g; (void)r; }
int64_t jc_pes_getJavaInitializationString(int64_t o) { (void)o; return str_cstr("null"); }
int64_t jc_pes_getAsText(int64_t o) {
  bean_editor *e = editor_of(o);
  if (e->value == 0) return 0;
  return object_to_string_obj(e->value);
}
void jc_pes_setAsText(int64_t o, int64_t text) {
  (void)o; (void)text;
  throw_exc("java/lang/IllegalArgumentException", "No editor for value");
}
int64_t jc_pes_getTags(int64_t o) { (void)o; return 0; }
int64_t jc_pes_getCustomEditor(int64_t o) { (void)o; return 0; }
int32_t jc_pes_supportsCustomEditor(int64_t o) { (void)o; return 0; }
void jc_pes_addListener(int64_t o, int64_t l) { support_add(&editor_ensure(o)->listeners, 0, l); }
void jc_pes_removeListener(int64_t o, int64_t l) { support_remove(&editor_ensure(o)->listeners, 0, l); }
void jc_pes_firePropertyChange(int64_t o) {
  bean_editor *e = editor_ensure(o);
  int64_t evt = make_pcevent(o, 0, 0, e->value);
  support_fire(&e->listeners, evt, "java/beans/PropertyChangeListener", "propertyChange", 0);
}

/* PropertyEditorManager registry */
typedef struct bean_editor_reg { int64_t type, editor; } bean_editor_reg;
static bean_editor_reg *g_editor_regs;
static int32_t g_editor_reg_n, g_editor_reg_cap;
static int64_t g_editor_path;

void jc_pem_init(int64_t o) { (void)o; }
void jc_pem_registerEditor(int64_t target, int64_t editor) {
  if (target == 0) return;
  for (int32_t i = 0; i < g_editor_reg_n; i++) {
    if (g_editor_regs[i].type == target) { g_editor_regs[i].editor = editor; return; }
  }
  if (g_editor_reg_n == g_editor_reg_cap) {
    int32_t nc = g_editor_reg_cap ? g_editor_reg_cap * 2 : 8;
    bean_editor_reg *nr = (bean_editor_reg *)GC_MALLOC(sizeof(bean_editor_reg) * (size_t)nc);
    if (g_editor_reg_n > 0) memcpy(nr, g_editor_regs, sizeof(bean_editor_reg) * (size_t)g_editor_reg_n);
    g_editor_regs = nr;
    g_editor_reg_cap = nc;
  }
  g_editor_regs[g_editor_reg_n].type = target;
  g_editor_regs[g_editor_reg_n].editor = editor;
  g_editor_reg_n++;
}
int64_t jc_pem_findEditor(int64_t target) {
  if (target == 0) return 0;
  for (int32_t i = 0; i < g_editor_reg_n; i++) {
    if (g_editor_regs[i].type != target) continue;
    int64_t out = 0;
    if (g_editor_regs[i].editor && jc_reflect_new_instance_noarg((jc_class *)(intptr_t)g_editor_regs[i].editor, &out))
      return out;
    return 0;
  }
  const char *n = class_name_c((jc_class *)(intptr_t)target);
  if (strcmp(n, "java/lang/String") == 0 || strcmp(n, "java/lang/Integer") == 0 ||
      strcmp(n, "int") == 0) {
    int64_t out = 0;
    if (jc_reflect_new_instance_noarg(jc_class_for_name("java/beans/PropertyEditorSupport"), &out)) return out;
  }
  return 0;
}
int64_t jc_pem_getEditorSearchPath(void) {
  if (g_editor_path == 0) {
    int64_t arr = new_array_ref("[Ljava/lang/String;", 1);
    array_set(arr, 0, str_cstr("sun.beans.editors"));
    g_editor_path = arr;
  }
  return g_editor_path;
}
void jc_pem_setEditorSearchPath(int64_t arr) { g_editor_path = arr; }

/* Beans */
static int32_t g_design_time, g_gui_available;
void jc_beans_init(int64_t o) { (void)o; }
int32_t jc_beans_isDesignTime(void) { return g_design_time; }
int32_t jc_beans_isGuiAvailable(void) { return g_gui_available; }
void jc_beans_setDesignTime(int32_t v) { g_design_time = v != 0; }
void jc_beans_setGuiAvailable(int32_t v) { g_gui_available = v != 0; }

static int64_t beans_resolve_class(int64_t loader, int64_t className) {
  if (className == 0) throw_exc("java/lang/NullPointerException", "beanName");
  char *name = to_utf8(className);
  char buf[512];
  size_t n = strlen(name);
  if (n >= sizeof buf) n = sizeof buf - 1;
  memcpy(buf, name, n);
  buf[n] = 0;
  for (size_t i = 0; i < n; i++) if (buf[i] == '.') buf[i] = '/';
  if (loader != 0) {
    jc_class *k = (jc_class *)(intptr_t)jc_reflect_forName_init(className, 1, loader);
    return (int64_t)(intptr_t)k;
  }
  jc_class *k = jc_class_for_name(buf);
  if (!k) {
    k = (jc_class *)(intptr_t)jc_reflect_forName(className);
  }
  return (int64_t)(intptr_t)k;
}
int64_t jc_beans_instantiate(int64_t loader, int64_t name) {
  int64_t cls = beans_resolve_class(loader, name);
  if (cls == 0) return 0;
  int64_t out = 0;
  if (!jc_reflect_new_instance_noarg((jc_class *)(intptr_t)cls, &out))
    throw_exc("java/lang/InstantiationException", "no no-arg constructor");
  return out;
}
int64_t jc_beans_instantiate_ctx(int64_t loader, int64_t name, int64_t ctx) {
  (void)ctx;
  return jc_beans_instantiate(loader, name);
}
int64_t jc_beans_getInstanceOf(int64_t obj, int64_t cls) {
  (void)cls;
  return obj;
}
int32_t jc_beans_isInstanceOf(int64_t obj, int64_t cls) {
  if (obj == 0 || cls == 0) return 0;
  return jc_class_isInstance((jc_class *)(intptr_t)cls, obj);
}

/* ------------------------------------------------------------- EventHandler */

typedef struct bean_eventh {
  int64_t target;
  int64_t action;
  int64_t event_property;
  int64_t listener_method;
} bean_eventh;

static bean_eventh *eventh_of(int64_t o) {
  bean_eventh *e = (bean_eventh *)state_of(o);
  if (!e) jc_throw_null();
  return e;
}
void jc_eventh_init(int64_t o, int64_t target, int64_t action, int64_t prop, int64_t lm) {
  bean_eventh *e = (bean_eventh *)ensure_state(o, sizeof(*e));
  e->target = target;
  e->action = action;
  e->event_property = prop;
  e->listener_method = lm;
}
int64_t jc_eventh_getTarget(int64_t o) { return eventh_of(o)->target; }
int64_t jc_eventh_getAction(int64_t o) { return eventh_of(o)->action; }
int64_t jc_eventh_getEventPropertyName(int64_t o) { return eventh_of(o)->event_property; }
int64_t jc_eventh_getListenerMethodName(int64_t o) { return eventh_of(o)->listener_method; }

static int64_t get_property_value(int64_t obj, const char *prop) {
  if (obj == 0 || prop == NULL || *prop == 0) return obj;
  jc_class *ok = jc_class_of(obj);
  if (ok && ok->name) {
    if (strcmp(ok->name, "java/beans/PropertyChangeEvent") == 0 ||
        strcmp(ok->name, "java/beans/IndexedPropertyChangeEvent") == 0) {
      int64_t *st = (int64_t *)state16_of(obj);
      if (strcmp(prop, "newValue") == 0) return st ? st[3] : 0;
      if (strcmp(prop, "oldValue") == 0) return st ? st[2] : 0;
      if (strcmp(prop, "propertyName") == 0) return st ? st[1] : 0;
      if (strcmp(prop, "propagationId") == 0) return st ? st[4] : 0;
      if (strcmp(prop, "source") == 0) return st ? st[0] : 0;
      if (strcmp(prop, "index") == 0 && st) return boxed_int((int32_t)st[5]);
    } else if (strcmp(ok->name, "java/util/EventObject") == 0) {
      if (strcmp(prop, "source") == 0) return jc_evt_getSource(obj);
    } else if (strcmp(ok->name, "java/awt/event/ActionEvent") == 0) {
      int64_t *st = (int64_t *)state16_of(obj);
      if (st) {
        if (strcmp(prop, "actionCommand") == 0) return st[1];
        if (strcmp(prop, "source") == 0) return jc_evt_getSource(obj);
        if (strcmp(prop, "when") == 0) return st[2];
        if (strcmp(prop, "id") == 0) return boxed_int((int32_t)st[3]);
        if (strcmp(prop, "modifiers") == 0) return boxed_int((int32_t)(st[3] >> 32));
      }
    }
  }
  char up[256];
  size_t n = strlen(prop);
  if (n > 240) n = 240;
  up[0] = (char)toupper((unsigned char)prop[0]);
  memcpy(up + 1, prop + 1, n - 1 > 0 ? n - 1 : 0);
  up[n] = 0;
  char gname[260], iname[260];
  snprintf(gname, sizeof gname, "get%s", up);
  snprintf(iname, sizeof iname, "is%s", up);
  int64_t m = find_method_obj(jc_class_of(obj), gname, 0, 0);
  if (!m) m = find_method_obj(jc_class_of(obj), iname, 0, 0);
  if (!m) m = find_method_obj(jc_class_of(obj), prop, 0, 0);
  if (!m) return 0;
  return invoke_method(m, obj, new_object_array(0));
}

static int64_t apply_property_path(int64_t event, const char *path) {
  if (path == NULL || *path == 0) return event;
  char buf[512];
  snprintf(buf, sizeof buf, "%s", path);
  int64_t cur = event;
  char *start = buf;
  while (start && *start) {
    char *dot = strchr(start, '.');
    if (dot) *dot = 0;
    cur = get_property_value(cur, start);
    if (!cur) return 0;
    start = dot ? dot + 1 : NULL;
  }
  return cur;
}

static int64_t default_value_for_return(const char *desc) {
  char k = desc_return_kind(desc);
  switch (k) {
    case 'Z': return boxed_boolean(0);
    case 'B': return boxed_byte(0);
    case 'C': return boxed_char(0);
    case 'S': return boxed_short(0);
    case 'I': return boxed_int(0);
    case 'J': return boxed_long(0);
    case 'F': return boxed_float(0);
    case 'D': return boxed_double(0);
    default: return 0;
  }
}

int64_t jc_eventh_invoke(int64_t self, int64_t proxy, int64_t method, int64_t args) {
  (void)proxy;
  bean_eventh *h = eventh_of(self);
  const char *mname = method ? jc_member_name_c(method) : "";
  if (h->listener_method != 0 && !obj_str_eq(h->listener_method, mname)) {
    return default_value_for_return(method ? jc_member_desc_c(method) : "()V");
  }
  int32_t argc = array_len(args);
  int64_t event = argc > 0 ? array_get(args, 0) : 0;
  int64_t targs;
  int64_t target = h->target;
  char *action = h->action ? to_utf8(h->action) : dup_c("");
  char *prop = h->event_property ? to_utf8(h->event_property) : NULL;
  if (prop && *prop) {
    int64_t value = apply_property_path(event, prop);
    targs = new_object_array(1);
    array_set(targs, 0, value);
  } else {
    targs = new_object_array(0);
  }
  int64_t m = find_method_obj(jc_class_of(target), action, array_len(targs), 0);
  if (m == 0) {
    throw_exc("java/lang/RuntimeException", "No method called on target");
    return 0;
  }
  return invoke_method(m, target, targs);
}

static int64_t eventh_make(int64_t target, int64_t action, int64_t prop, int64_t lm) {
  int64_t h = new_obj("java/beans/EventHandler");
  jc_eventh_init(h, target, action, prop, lm);
  return jc_proxy_new(h);
}
int64_t jc_eventh_create3(int64_t iface, int64_t target, int64_t action) {
  (void)iface;
  return eventh_make(target, action, 0, 0);
}
int64_t jc_eventh_create4(int64_t iface, int64_t target, int64_t action, int64_t prop) {
  (void)iface;
  return eventh_make(target, action, prop, 0);
}
int64_t jc_eventh_create5(int64_t iface, int64_t target, int64_t action, int64_t prop, int64_t lm) {
  (void)iface;
  return eventh_make(target, action, prop, lm);
}

/* ---------------------------------------------------- Statement / Expression */

typedef struct bean_statement {
  int64_t target;
  int64_t method_name;
  int64_t args;
  int64_t value;
  int32_t unbound;
  int32_t has_value;
} bean_statement;

static bean_statement *stmt_of(int64_t o) {
  bean_statement *s = (bean_statement *)state_of(o);
  if (!s) jc_throw_null();
  return s;
}
static bean_statement *stmt_ensure(int64_t o) {
  return (bean_statement *)ensure_state(o, sizeof(bean_statement));
}

static int64_t find_ctor_by_argc(jc_class *cls, int32_t argc) {
  int64_t arr = jc_reflect_getDeclaredConstructors((int64_t)(intptr_t)cls);
  int32_t n = array_len(arr);
  for (int32_t i = 0; i < n; i++) {
    int64_t m = array_get(arr, i);
    if (desc_param_count(jc_member_desc_c(m)) == argc) return m;
  }
  return 0;
}

static int64_t new_instance_args(jc_class *cls, int64_t args) {
  if (!cls) return 0;
  int32_t argc = array_len(args);
  if (argc == 0) {
    int64_t out = 0;
    if (jc_reflect_new_instance_noarg(cls, &out)) return out;
  }
  int64_t ctor = find_ctor_by_argc(cls, argc);
  if (!ctor) {
    /* Common Java runtime classes with built-in constructors. */
    const char *n = cls->name;
    if (strcmp(n, "java/lang/String") == 0) return str_cstr("");
    if (strcmp(n, "java/lang/StringBuilder") == 0 || strcmp(n, "java/lang/StringBuffer") == 0) return jc_sb_new();
    if (strcmp(n, "java/util/ArrayList") == 0 || strcmp(n, "java/util/LinkedList") == 0 ||
        strcmp(n, "java/util/HashSet") == 0 || strcmp(n, "java/util/LinkedHashSet") == 0 ||
        strcmp(n, "java/util/HashMap") == 0 || strcmp(n, "java/util/LinkedHashMap") == 0) {
      int64_t o = new_obj(n);
      if (strstr(n, "List") || strcmp(n, "java/util/ArrayList") == 0) jc_list_init(o);
      else if (strstr(n, "Set")) jc_hashset_init(o);
      else jc_map_init(o);
      return o;
    }
    if (argc == 0) {
      int64_t o = new_obj(cls->name);
      return o;
    }
    throw_exc("java/lang/InstantiationException", "no matching constructor");
    return 0;
  }
  return jc_reflect_constructor_newInstance(ctor, args);
}

static int32_t is_list_class(const char *n) {
  return strstr(n, "ArrayList") != NULL || strstr(n, "LinkedList") != NULL ||
         strcmp(n, "java/util/List") == 0 || strcmp(n, "java/util/Collections$SingletonList") == 0;
}
static int32_t is_set_class(const char *n) {
  return strstr(n, "HashSet") != NULL || strstr(n, "TreeSet") != NULL ||
         strstr(n, "EnumSet") != NULL || strcmp(n, "java/util/Set") == 0;
}
static int32_t is_map_class(const char *n) {
  return strstr(n, "HashMap") != NULL || strstr(n, "TreeMap") != NULL ||
         strcmp(n, "java/util/Map") == 0 || strcmp(n, "java/util/Properties") == 0 ||
         strstr(n, "Hashtable") != NULL;
}

/* Invoke common JDK builtin methods that have no compiled reflection body. */
static int32_t call_builtin_method(int64_t target, const char *name, int64_t args, int64_t *out) {
  jc_class *k = jc_class_of(target);
  const char *cn = k ? k->name : "";
  int32_t argc = array_len(args);
  int64_t a0 = argc > 0 ? array_get(args, 0) : 0;
  int64_t a1 = argc > 1 ? array_get(args, 1) : 0;
  if (is_list_class(cn) || strcmp(cn, "java/util/Collection") == 0) {
    if (strcmp(name, "add") == 0 && argc == 1) { *out = boxed_boolean(jc_list_add(target, a0)); return 1; }
    if (strcmp(name, "add") == 0 && argc == 2) { jc_list_add_at(target, (int32_t)jc_unbox(a0), a1); *out = 0; return 1; }
    if (strcmp(name, "get") == 0 && argc == 1) { *out = jc_list_get(target, (int32_t)jc_unbox(a0)); return 1; }
    if (strcmp(name, "set") == 0 && argc == 2) { *out = jc_list_set(target, (int32_t)jc_unbox(a0), a1); return 1; }
    if (strcmp(name, "remove") == 0 && argc == 1) {
      if (a0 != 0 && jc_class_of(a0) == jc_class_for_name("java/lang/Integer")) {
        *out = jc_list_remove_at(target, (int32_t)jc_unbox(a0));
      } else {
        *out = boxed_boolean(jc_list_remove_obj(target, a0));
      }
      return 1;
    }
    if (strcmp(name, "size") == 0) { *out = boxed_int(jc_list_size(target)); return 1; }
    if (strcmp(name, "clear") == 0) { jc_list_init(target); *out = 0; return 1; }
    if (strcmp(name, "isEmpty") == 0) { *out = boxed_boolean(jc_list_size(target) == 0); return 1; }
    if (strcmp(name, "contains") == 0) { *out = boxed_boolean(jc_list_contains(target, a0)); return 1; }
  }
  if (is_map_class(cn)) {
    if (strcmp(name, "put") == 0 && argc == 2) { *out = jc_map_put(target, a0, a1); return 1; }
    if (strcmp(name, "get") == 0 && argc == 1) { *out = jc_map_get(target, a0); return 1; }
    if (strcmp(name, "remove") == 0 && argc == 1) { *out = jc_map_remove(target, a0); return 1; }
    if (strcmp(name, "containsKey") == 0 && argc == 1) { *out = boxed_boolean(jc_map_contains(target, a0)); return 1; }
    if (strcmp(name, "size") == 0) { *out = boxed_int(jc_map_size(target)); return 1; }
    if (strcmp(name, "clear") == 0) { jc_map_clear(target); *out = 0; return 1; }
    if (strcmp(name, "isEmpty") == 0) { *out = boxed_boolean(jc_map_size(target) == 0); return 1; }
  }
  if (is_set_class(cn)) {
    if (strcmp(name, "add") == 0 && argc == 1) { *out = boxed_boolean(jc_set_add(target, a0)); return 1; }
    if (strcmp(name, "remove") == 0 && argc == 1) { *out = boxed_boolean(jc_set_remove(target, a0)); return 1; }
    if (strcmp(name, "contains") == 0 && argc == 1) { *out = boxed_boolean(jc_set_contains(target, a0)); return 1; }
    if (strcmp(name, "size") == 0) { *out = boxed_int(jc_coll_size(target)); return 1; }
    if (strcmp(name, "clear") == 0) { jc_set_clear(target); *out = 0; return 1; }
    if (strcmp(name, "isEmpty") == 0) { *out = boxed_boolean(jc_coll_size(target) == 0); return 1; }
  }
  if (strcmp(cn, "java/util/Properties") == 0) {
    if (strcmp(name, "setProperty") == 0 && argc == 2) { *out = jc_map_put(target, a0, a1); return 1; }
    if (strcmp(name, "getProperty") == 0 && argc == 1) { *out = jc_map_get(target, a0); return 1; }
  }
  if (strcmp(cn, "java/lang/StringBuilder") == 0 || strcmp(cn, "java/lang/StringBuffer") == 0) {
    if (strcmp(name, "append") == 0 && argc == 1) { jc_sb_append_obj(target, a0); *out = target; return 1; }
    if (strcmp(name, "toString") == 0) { *out = jc_sb_to_string(target); return 1; }
  }
  return 0;
}

/* Invoke a method on target by name using argument Object[]. Returns 0 if
   no such method/builtin handler exists. */
static int64_t invoke_general(int64_t target, const char *name, int64_t args, int32_t *ok) {
  *ok = 0;
  if (!target) return 0;
  if (jc_is_class_object(target)) {
    jc_class *cls = (jc_class *)(intptr_t)target;
    int32_t cargc = array_len(args);
    int64_t ca0 = cargc > 0 ? array_get(args, 0) : 0;
    if (strcmp(name, "new") == 0) { *ok = 1; return new_instance_args(cls, args); }
    if (strcmp(name, "newInstance") == 0) {
      int64_t out = 0;
      if (!jc_reflect_new_instance_noarg(cls, &out)) throw_exc("java/lang/InstantiationException", "no ctor");
      *ok = 1;
      return out;
    }
    int64_t m = find_method_obj(cls, name, array_len(args), 2);
    if (m) { *ok = 1; return invoke_method(m, 0, args); }
    const char *cn = cls->name;
    if (strcmp(name, "valueOf") == 0 && array_len(args) == 1) {
      int32_t aok = 1;
      if (strcmp(cn, "java/lang/Integer") == 0) { *ok = 1; return boxed_int(jc_string_to_int(ca0)); }
      if (strcmp(cn, "java/lang/Long") == 0) { *ok = 1; return boxed_long(jc_string_to_long(ca0)); }
      if (strcmp(cn, "java/lang/Short") == 0) { *ok = 1; return boxed_short((int32_t)jc_string_to_long(ca0)); }
      if (strcmp(cn, "java/lang/Byte") == 0) { *ok = 1; return boxed_byte((int32_t)jc_string_to_long(ca0)); }
      if (strcmp(cn, "java/lang/Double") == 0) { *ok = 1; return boxed_double(jc_double_parse(ca0)); }
      if (strcmp(cn, "java/lang/Float") == 0) { *ok = 1; return boxed_float(jc_float_parse(ca0)); }
      if (strcmp(cn, "java/lang/Boolean") == 0) {
        char *t = to_utf8(ca0);
        *ok = 1; return boxed_boolean(t && strcmp(t, "true") == 0);
      }
      if (strcmp(cn, "java/lang/String") == 0) { *ok = 1; return object_to_string_obj(ca0); }
      (void)aok;
    }
    if (strcmp(cn, "java/lang/Class") == 0 && strcmp(name, "forName") == 0 && array_len(args) >= 1) {
      int64_t k = jc_reflect_forName(ca0);
      *ok = 1;
      return k;
    }
    return 0;
  }
  int64_t m = find_method_obj(jc_class_of(target), name, array_len(args), 0);
  if (m) { *ok = 1; return invoke_method(m, target, args); }
  int64_t out = 0;
  if (call_builtin_method(target, name, args, &out)) { *ok = 1; return out; }
  return 0;
}

void jc_stmt_init(int64_t o, int64_t target, int64_t method_name, int64_t args) {
  bean_statement *s = stmt_ensure(o);
  s->target = target;
  s->method_name = method_name;
  s->args = args;
  s->unbound = 1;
}
int64_t jc_stmt_getTarget(int64_t o) { return stmt_of(o)->target; }
int64_t jc_stmt_getMethodName(int64_t o) { return stmt_of(o)->method_name; }
int64_t jc_stmt_getArguments(int64_t o) { return stmt_of(o)->args; }
void jc_stmt_execute(int64_t o) {
  bean_statement *s = stmt_of(o);
  char *mn = s->method_name ? to_utf8(s->method_name) : dup_c("");
  int32_t ok = 0;
  int64_t r = invoke_general(s->target, mn, s->args, &ok);
  if (!ok) throw_exc("java/lang/NoSuchMethodException", mn);
  s->value = r;
  s->unbound = 0;
  s->has_value = 1;
}
int64_t jc_stmt_toString(int64_t o) {
  bean_statement *s = stmt_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '<');
  if (s->target) jc_sb_append_str(sb, object_to_string_obj(s->target));
  jc_sb_append_char(sb, '.');
  if (s->method_name) jc_sb_append_str(sb, s->method_name);
  jc_sb_append_char(sb, '(');
  int32_t n = array_len(s->args);
  for (int32_t i = 0; i < n; i++) {
    if (i) jc_sb_append_str(sb, str_cstr(", "));
    int64_t v = array_get(s->args, i);
    if (v) jc_sb_append_str(sb, object_to_string_obj(v));
    else jc_sb_append_str(sb, str_cstr("null"));
  }
  jc_sb_append_str(sb, str_cstr(")>"));
  return jc_sb_to_string(sb);
}

void jc_expr_init(int64_t o, int64_t target, int64_t method_name, int64_t args) {
  jc_stmt_init(o, target, method_name, args);
  stmt_of(o)->unbound = 1;
}
void jc_expr_init4(int64_t o, int64_t value, int64_t target, int64_t method_name, int64_t args) {
  jc_stmt_init(o, target, method_name, args);
  bean_statement *s = stmt_of(o);
  s->value = value;
  s->has_value = value != 0;
  s->unbound = value == 0;
}
void jc_expr_execute(int64_t o) { jc_stmt_execute(o); }
int64_t jc_expr_getValue(int64_t o) {
  bean_statement *s = stmt_of(o);
  if (s->unbound) jc_stmt_execute(o);
  return s->value;
}
void jc_expr_setValue(int64_t o, int64_t v) {
  bean_statement *s = stmt_of(o);
  s->value = v;
  s->unbound = 0;
  s->has_value = 1;
}
int64_t jc_expr_toString(int64_t o) {
  bean_statement *s = stmt_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, str_cstr("<? "));
  jc_sb_append_str(sb, jc_stmt_toString(o));
  if (!s->unbound) {
    jc_sb_append_str(sb, str_cstr(" = "));
    if (s->value) jc_sb_append_str(sb, object_to_string_obj(s->value));
    else jc_sb_append_str(sb, str_cstr("null"));
  }
  jc_sb_append_str(sb, str_cstr(">"));
  return jc_sb_to_string(sb);
}

/* -------------------------------------------------------------- Encoder */

typedef struct bean_encoder {
  int64_t exception_listener;
  int64_t delegates;
  int64_t owner;
  int64_t out;
  int64_t charset;
  int32_t declaration;
  int32_t indentation;
  int32_t closed;
  int32_t wrote_header;
  int32_t depth;
  int32_t id_seq;
  int32_t _pad;
  int64_t self;
  int64_t *count_objs;
  int32_t *count_vals;
  int32_t count_n, count_cap;
  int64_t *id_objs;
  int32_t *id_vals;
  int32_t id_n, id_cap;
  int32_t emit_id;
  char *buf;
  size_t len, cap;
} bean_encoder;

static bean_encoder *enc_of(int64_t o) {
  bean_encoder *e = (bean_encoder *)state_of(o);
  if (!e) jc_throw_null();
  return e;
}
static bean_encoder *enc_ensure(int64_t o) {
  bean_encoder *e = (bean_encoder *)ensure_state(o, sizeof(bean_encoder));
  if (!e->delegates) e->delegates = new_map();
  e->self = o;
  return e;
}
void jc_enc_init(int64_t o) { (void)enc_ensure(o); }
void jc_enc_setExceptionListener(int64_t o, int64_t l) { enc_ensure(o)->exception_listener = l; }
int64_t jc_enc_getExceptionListener(int64_t o) { return enc_of(o)->exception_listener; }
int64_t jc_enc_getPersistenceDelegate(int64_t o, int64_t cls) {
  bean_encoder *e = enc_ensure(o);
  if (!cls) return 0;
  return jc_map_get(e->delegates, cls);
}
void jc_enc_setPersistenceDelegate(int64_t o, int64_t cls, int64_t del) {
  bean_encoder *e = enc_ensure(o);
  if (cls != 0) jc_map_put(e->delegates, cls, del);
}
int64_t jc_enc_get(int64_t o, int64_t obj) { (void)o; return obj; }
int64_t jc_enc_remove(int64_t o, int64_t obj) { (void)o; return obj; }
void jc_xenc_writeObject(int64_t o, int64_t obj);
void jc_xenc_writeStatement(int64_t o, int64_t st);
void jc_xenc_writeExpression(int64_t o, int64_t expr);
void jc_enc_writeStatement(int64_t o, int64_t st) {
  if (o != 0 && jc_class_of(o) && strcmp(jc_class_of(o)->name, "java/beans/XMLEncoder") == 0) {
    jc_xenc_writeStatement(o, st);
    return;
  }
  (void)st;
}
void jc_enc_writeExpression(int64_t o, int64_t expr) {
  if (o != 0 && jc_class_of(o) && strcmp(jc_class_of(o)->name, "java/beans/XMLEncoder") == 0) {
    jc_xenc_writeExpression(o, expr);
    return;
  }
  (void)expr;
}
void jc_enc_writeObject(int64_t o, int64_t obj) {
  if (o != 0 && jc_class_of(o) && strcmp(jc_class_of(o)->name, "java/beans/XMLEncoder") == 0) {
    jc_xenc_writeObject(o, obj);
    return;
  }
  (void)obj;
}

/* PersistenceDelegate */
void jc_pdleg_write_base(int64_t del, int64_t obj, int64_t enc) { (void)del; (void)obj; (void)enc; }
void jc_dpd_init(int64_t o) { (void)ensure_state(o, 16); }
void jc_dpd_init_props(int64_t o, int64_t props) { (void)o; (void)props; }

/* XML buffer helpers */
static void enc_putn(bean_encoder *e, const char *s, size_t n) {
  if (n == 0) return;
  if (e->len + n + 1 > e->cap) {
    size_t cap = e->cap ? e->cap : 1024;
    while (cap < e->len + n + 1) cap *= 2;
    char *nb = (char *)GC_MALLOC(cap);
    if (e->len) memcpy(nb, e->buf, e->len);
    e->buf = nb;
    e->cap = cap;
  }
  memcpy(e->buf + e->len, s, n);
  e->len += n;
  e->buf[e->len] = 0;
}
static void enc_puts(bean_encoder *e, const char *s) { if (s) enc_putn(e, s, strlen(s)); }
static void enc_putc(bean_encoder *e, char c) { enc_putn(e, &c, 1); }
static void enc_indent(bean_encoder *e) {
  for (int i = 0; i < e->depth; i++) enc_putc(e, ' ');
}
static void enc_escape(bean_encoder *e, const char *s) {
  if (!s) return;
  for (; *s; s++) {
    switch (*s) {
      case '&': enc_puts(e, "&amp;"); break;
      case '<': enc_puts(e, "&lt;"); break;
      case '>': enc_puts(e, "&gt;"); break;
      case '"': enc_puts(e, "&quot;"); break;
      case '\'': enc_puts(e, "&apos;"); break;
      default: enc_putc(e, *s); break;
    }
  }
}
static void enc_escape_obj(bean_encoder *e, int64_t s) {
  char *u = s ? to_utf8(s) : NULL;
  enc_escape(e, u ? u : "");
}
static void enc_flush_buffer(bean_encoder *e) {
  if (e->len > 0 && e->out != 0) {
    jc_out_write_bytes_any(e->out, (const uint8_t *)e->buf, (int32_t)e->len);
    e->len = 0;
    if (e->buf) e->buf[0] = 0;
  }
}

static const char *dotted_class_name(jc_class *k, char *buf, size_t cap) {
  const char *n = class_name_c(k);
  size_t i = 0;
  for (; n[i] && i + 1 < cap; i++) buf[i] = n[i] == '/' ? '.' : n[i];
  buf[i] = 0;
  return buf;
}

static void enc_header(bean_encoder *e) {
  if (e->wrote_header) return;
  e->wrote_header = 1;
  if (e->declaration) {
    enc_puts(e, "<?xml version=\"1.0\" encoding=\"");
    if (e->charset) enc_escape_obj(e, e->charset);
    else enc_puts(e, "UTF-8");
    enc_puts(e, "\"?>\n");
  }
  int64_t ver = 0;
  jc_class *sys = jc_class_for_name("java/lang/System");
  if (sys) {
    int64_t key = str_cstr("java.version");
    ver = jc_reflect_try_invoke(0, "", 0, NULL, NULL) ? 0 : 0;
    (void)key; (void)sys;
  }
  enc_puts(e, "<java version=\"1.8.0\" class=\"java.beans.XMLDecoder\">\n");
}

/* declaration for object encoder */
static void enc_value(bean_encoder *e, int64_t v, int32_t depth_limit);

static int32_t is_simple_value(int64_t v) {
  if (v == 0 || jc_is_class_object(v)) return 1;
  jc_class *k = jc_class_of(v);
  if (!k || !k->name) return 1;
  const char *n = k->name;
  if (strcmp(n, "java/lang/String") == 0) return 1;
  if (strncmp(n, "java/lang/", 10) == 0 &&
      (strcmp(n, "java/lang/Boolean") == 0 || strcmp(n, "java/lang/Byte") == 0 ||
       strcmp(n, "java/lang/Character") == 0 || strcmp(n, "java/lang/Short") == 0 ||
       strcmp(n, "java/lang/Integer") == 0 || strcmp(n, "java/lang/Long") == 0 ||
       strcmp(n, "java/lang/Float") == 0 || strcmp(n, "java/lang/Double") == 0)) return 1;
  return 0;
}
static int enc_count_get(bean_encoder *e, int64_t v) {
  for (int32_t i = 0; i < e->count_n; i++) if (e->count_objs[i] == v) return e->count_vals[i];
  return 0;
}
static void enc_count_bump(bean_encoder *e, int64_t v) {
  for (int32_t i = 0; i < e->count_n; i++) {
    if (e->count_objs[i] == v) { e->count_vals[i]++; return; }
  }
  if (e->count_n == e->count_cap) {
    int32_t nc = e->count_cap ? e->count_cap * 2 : 16;
    int64_t *no = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    int32_t *nv = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)nc);
    if (e->count_n > 0) {
      memcpy(no, e->count_objs, sizeof(int64_t) * (size_t)e->count_n);
      memcpy(nv, e->count_vals, sizeof(int32_t) * (size_t)e->count_n);
    }
    e->count_objs = no; e->count_vals = nv; e->count_cap = nc;
  }
  e->count_objs[e->count_n] = v;
  e->count_vals[e->count_n] = 1;
  e->count_n++;
}
static void enc_count_reset(bean_encoder *e) { e->count_n = 0; }
static int enc_id_get(bean_encoder *e, int64_t v) {
  for (int32_t i = 0; i < e->id_n; i++) if (e->id_objs[i] == v) return e->id_vals[i];
  return -1;
}
static void enc_id_set(bean_encoder *e, int64_t v, int32_t id) {
  for (int32_t i = 0; i < e->id_n; i++) {
    if (e->id_objs[i] == v) { e->id_vals[i] = id; return; }
  }
  if (e->id_n == e->id_cap) {
    int32_t nc = e->id_cap ? e->id_cap * 2 : 16;
    int64_t *no = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    int32_t *nv = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)nc);
    if (e->id_n > 0) {
      memcpy(no, e->id_objs, sizeof(int64_t) * (size_t)e->id_n);
      memcpy(nv, e->id_vals, sizeof(int32_t) * (size_t)e->id_n);
    }
    e->id_objs = no; e->id_vals = nv; e->id_cap = nc;
  }
  e->id_objs[e->id_n] = v;
  e->id_vals[e->id_n] = id;
  e->id_n++;
}
typedef struct beans_invoke_ctx { int64_t method, obj, args, result; } beans_invoke_ctx;
void jc_beans_invoke_thunk(int64_t p) {
  beans_invoke_ctx *ctx = (beans_invoke_ctx *)(intptr_t)p;
  ctx->result = jc_reflect_method_invoke(ctx->method, ctx->obj, ctx->args);
}

static void enc_count_value(bean_encoder *e, int64_t v, int32_t depth) {
  if (depth > 50 || is_simple_value(v)) return;
  int old = enc_count_get(e, v);
  enc_count_bump(e, v);
  if (old >= 1) return;
  jc_class *k = jc_class_of(v);
  const char *n = k && k->name ? k->name : "";
  if (k && k->kind == JC_KIND_ARRAY) {
    jc_array *a = (jc_array *)(intptr_t)v;
    if (a->elem_size == 8) {
      for (int32_t i = 0; i < a->length; i++)
        enc_count_value(e, *(int64_t *)(a->data + (size_t)i * 8), depth + 1);
    }
    return;
  }
  if (is_map_class(n)) {
    jc_map *m = (jc_map *)(intptr_t)v;
    for (int32_t i = 0; i < m->size; i++) {
      enc_count_value(e, m->keys[i], depth + 1);
      enc_count_value(e, m->vals[i], depth + 1);
    }
    return;
  }
  if (is_list_class(n) || is_set_class(n)) {
    jc_list *l = (jc_list *)(intptr_t)v;
    if (l && l->size > 0 && l->elems) {
      for (int32_t i = 0; i < l->size; i++) enc_count_value(e, l->elems[i], depth + 1);
    }
    return;
  }
  /* user bean properties */
  int64_t pds = build_default_properties(k, NULL);
  int32_t np = array_len(pds);
  for (int32_t i = 0; i < np; i++) {
    int64_t pd = array_get(pds, i);
    bean_feature *f = fd_of(pd);
    if (!f->read_m || !f->write_m) continue;
    beans_invoke_ctx ctx = {f->read_m, v, new_object_array(0), 0};
    int64_t exc = jc_catch_call1((void *)jc_beans_invoke_thunk, (int64_t)(intptr_t)&ctx);
    if (exc) continue;
    enc_count_value(e, ctx.result, depth + 1);
  }
}

static int32_t is_primitive_array_classname(const char *n) {
  return strcmp(n, "int") == 0 || strcmp(n, "long") == 0 || strcmp(n, "short") == 0 ||
         strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 || strcmp(n, "boolean") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0;
}

static void enc_array(bean_encoder *e, int64_t arr) {
  jc_array *a = (jc_array *)(intptr_t)arr;
  const char *kind = a->klass->name;
  if (a->klass->component) kind = a->klass->component->name;
  else if (kind[0] == '[') kind = kind + 1;
  char cbuf[256];
  if (is_primitive_array_classname(kind)) {
    snprintf(cbuf, sizeof cbuf, "%s", kind);
  } else {
    /* dotted component class name */
    const char *src = kind;
    if (*src == 'L') { src++; }
    size_t i = 0;
    for (; *src && *src != ';' && i + 1 < sizeof cbuf; i++) cbuf[i] = *src == '/' ? '.' : *src;
    cbuf[i] = 0;
  }
  enc_indent(e);
  enc_puts(e, "<array class=\"");
  enc_escape(e, cbuf);
  char lenbuf[64];
  if (e->emit_id >= 0)
    snprintf(lenbuf, sizeof lenbuf, "\" length=\"%d\" id=\"%d\">\n", a->length, e->emit_id);
  else
    snprintf(lenbuf, sizeof lenbuf, "\" length=\"%d\">\n", a->length);
  e->emit_id = -1;
  enc_puts(e, lenbuf);
  e->depth++;
  for (int32_t i = 0; i < a->length; i++) {
    enc_indent(e);
    char ibuf[32];
    snprintf(ibuf, sizeof ibuf, "<void index=\"%d\">\n", i);
    enc_puts(e, ibuf);
    e->depth++;
    int64_t val;
    int32_t is_prim = is_primitive_array_classname(kind);
    if (is_prim) {
      if (strcmp(kind, "int") == 0) val = boxed_int(*(int32_t *)(a->data + (size_t)i * 4));
      else if (strcmp(kind, "long") == 0) val = boxed_long(*(int64_t *)(a->data + (size_t)i * 8));
      else if (strcmp(kind, "short") == 0) val = boxed_short(*(int16_t *)(a->data + (size_t)i * 2));
      else if (strcmp(kind, "byte") == 0) val = boxed_byte(*(int8_t *)(a->data + (size_t)i));
      else if (strcmp(kind, "char") == 0) val = boxed_char(*(uint16_t *)(a->data + (size_t)i * 2));
      else if (strcmp(kind, "boolean") == 0) val = boxed_boolean(*(uint8_t *)(a->data + (size_t)i) != 0);
      else if (strcmp(kind, "float") == 0) val = boxed_float(*(uint32_t *)(a->data + (size_t)i * 4));
      else val = boxed_double(*(int64_t *)(a->data + (size_t)i * 8));
    } else {
      val = *(int64_t *)(a->data + (size_t)i * 8);
    }
    enc_value(e, val, 0);
    e->depth--;
    enc_indent(e);
    enc_puts(e, "</void>\n");
  }
  e->depth--;
  enc_indent(e);
  enc_puts(e, "</array>\n");
}

static void send_to_exception_listener(bean_encoder *e, int64_t exc);

static void enc_bean_properties(bean_encoder *e, int64_t obj) {
  jc_class *k = jc_class_of(obj);
  int64_t pds = build_default_properties(k, NULL);
  int32_t n = array_len(pds);
  for (int32_t i = 0; i < n; i++) {
    int64_t pd = array_get(pds, i);
    bean_feature *f = fd_of(pd);
    if (!f->read_m || !f->write_m) continue;
    if (f->indexed || f->idx_read_m || f->idx_write_m) continue;
    beans_invoke_ctx ctx = {f->read_m, obj, new_object_array(0), 0};
    int64_t exc = jc_catch_call1((void *)jc_beans_invoke_thunk, (int64_t)(intptr_t)&ctx);
    if (exc) { send_to_exception_listener(e, exc); continue; }
    int64_t val = ctx.result;
    if (f->name == 0) continue;
    enc_indent(e);
    enc_puts(e, "<void property=\"");
    enc_escape_obj(e, f->name);
    enc_puts(e, "\">\n");
    e->depth++;
    enc_value(e, val, 0);
    e->depth--;
    enc_indent(e);
    enc_puts(e, "</void>\n");
  }
}

static void send_to_exception_listener(bean_encoder *e, int64_t exc) {
  if (!e || e->exception_listener == 0 || exc == 0) return;
  int64_t args = new_object_array(1);
  array_set(args, 0, exc);
  int32_t ok = 0;
  invoke_general(e->exception_listener, "exceptionThrown", args, &ok);
}

void jc_pdleg_dispatch_write(int64_t del, int64_t obj, int64_t enc);
static void enc_object(bean_encoder *e, int64_t v) {
  jc_class *k = jc_class_of(v);
  const char *kn = k ? k->name : "";
  if (is_list_class(kn) || is_set_class(kn) || is_map_class(kn)) {
    char cbuf[512];
    dotted_class_name(k, cbuf, sizeof cbuf);
    enc_indent(e);
    enc_puts(e, "<object class=\"");
    enc_escape(e, cbuf);
    if (e->emit_id >= 0) {
      char idb[32];
      snprintf(idb, sizeof idb, "\" id=\"%d\">\n", e->emit_id);
      e->emit_id = -1;
      enc_puts(e, idb);
    } else enc_puts(e, "\">\n");
    e->depth++;
    if (is_map_class(kn)) {
      jc_map *m = (jc_map *)(intptr_t)v;
      for (int32_t i = 0; i < m->size; i++) {
        enc_indent(e);
        enc_puts(e, "<void method=\"put\">\n");
        e->depth++;
        enc_value(e, m->keys[i], 0);
        enc_value(e, m->vals[i], 0);
        e->depth--;
        enc_indent(e);
        enc_puts(e, "</void>\n");
      }
    } else {
      jc_list *l = (jc_list *)(intptr_t)v;
      for (int32_t i = 0; i < l->size; i++) {
        enc_indent(e);
        enc_puts(e, "<void method=\"add\">\n");
        e->depth++;
        enc_value(e, l->elems[i], 0);
        e->depth--;
        enc_indent(e);
        enc_puts(e, "</void>\n");
      }
    }
    e->depth--;
    enc_indent(e);
    enc_puts(e, "</object>\n");
    return;
  }
  /* Invoke a registered user persistence delegate when it overrides the
     base persistence hooks; otherwise use the default property encoder. */
  if (e->delegates) {
    int64_t del = jc_map_get(e->delegates, (int64_t)(intptr_t)k);
    if (del != 0) {
      int64_t wm = find_method_obj(jc_class_of(del), "writeObject", 2, 0);
      int64_t im = find_method_obj(jc_class_of(del), "instantiate", 2, 0);
      const char *dname = jc_class_of(del)->name;
      if (wm || im || strstr(dname, "$") != NULL) {
        jc_pdleg_dispatch_write(del, v, e->self);
        return;
      }
    }
  }
  char cbuf[512];
  dotted_class_name(k, cbuf, sizeof cbuf);
  enc_indent(e);
  enc_puts(e, "<object class=\"");
  enc_escape(e, cbuf);
  if (e->emit_id >= 0) {
    char idb[32];
    snprintf(idb, sizeof idb, "\" id=\"%d\">\n", e->emit_id);
    e->emit_id = -1;
    enc_puts(e, idb);
  } else enc_puts(e, "\">\n");
  e->depth++;
  enc_bean_properties(e, v);
  e->depth--;
  enc_indent(e);
  enc_puts(e, "</object>\n");
}

static void enc_value(bean_encoder *e, int64_t v, int32_t depth_limit) {
  if (depth_limit > 100) return;
  if (v == 0) {
    enc_indent(e);
    enc_puts(e, "<null/>\n");
    return;
  }
  if (jc_is_class_object(v)) {
    jc_class *k = (jc_class *)(intptr_t)v;
    char cbuf[512];
    dotted_class_name(k, cbuf, sizeof cbuf);
    enc_indent(e);
    enc_puts(e, "<class>");
    enc_escape(e, cbuf);
    enc_puts(e, "</class>\n");
    return;
  }
  jc_class *k = jc_class_of(v);
  const char *n = k ? k->name : "";
  if (strcmp(n, "java/lang/String") == 0) {
    enc_indent(e);
    enc_puts(e, "<string>");
    enc_escape_obj(e, v);
    enc_puts(e, "</string>\n");
    return;
  }
  if (k && k->kind == JC_KIND_ARRAY) {
    if (enc_count_get(e, v) > 1) {
      int id = enc_id_get(e, v);
      if (id >= 0) {
        enc_indent(e);
        char ib[64];
        snprintf(ib, sizeof ib, "<object idref=\"%d\"/>\n", id);
        enc_puts(e, ib);
        return;
      }
      int nid = e->id_seq++;
      enc_id_set(e, v, nid);
      e->emit_id = nid;
    }
    enc_array(e, v);
    return;
  }
  if (strcmp(n, "java/lang/Boolean") == 0) {
    enc_indent(e);
    enc_puts(e, jc_unbox(v) ? "<boolean>true</boolean>\n" : "<boolean>false</boolean>\n");
    return;
  }
  if (strcmp(n, "java/lang/Integer") == 0) {
    enc_indent(e);
    char b[64];
    snprintf(b, sizeof b, "<int>%d</int>\n", (int32_t)jc_unbox(v));
    enc_puts(e, b);
    return;
  }
  if (strcmp(n, "java/lang/Long") == 0) {
    enc_indent(e);
    char b[80];
    snprintf(b, sizeof b, "<long>%lld</long>\n", (long long)jc_unbox(v));
    enc_puts(e, b);
    return;
  }
  if (strcmp(n, "java/lang/Short") == 0) {
    enc_indent(e);
    char b[64];
    snprintf(b, sizeof b, "<short>%d</short>\n", (int32_t)jc_unbox(v));
    enc_puts(e, b);
    return;
  }
  if (strcmp(n, "java/lang/Byte") == 0) {
    enc_indent(e);
    char b[64];
    snprintf(b, sizeof b, "<byte>%d</byte>\n", (int32_t)jc_unbox(v));
    enc_puts(e, b);
    return;
  }
  if (strcmp(n, "java/lang/Character") == 0) {
    enc_indent(e);
    enc_puts(e, "<char>");
    char b[8];
    int32_t c = (int32_t)jc_unbox(v);
    if (c >= 32 && c < 127 && c != '<' && c != '&') enc_putc(e, (char)c);
    else snprintf(b, sizeof b, "\\u%04x", c), enc_puts(e, b);
    enc_puts(e, "</char>\n");
    return;
  }
  if (strcmp(n, "java/lang/Float") == 0) {
    enc_indent(e);
    int64_t f = jc_unbox(v);
    float fv;
    uint32_t u = (uint32_t)f;
    memcpy(&fv, &u, 4);
    char b[64];
    snprintf(b, sizeof b, "<float>%.9g</float>\n", (double)fv);
    enc_puts(e, b);
    return;
  }
  if (strcmp(n, "java/lang/Double") == 0) {
    enc_indent(e);
    int64_t d = jc_unbox(v);
    double dv;
    memcpy(&dv, &d, 8);
    char b[96];
    snprintf(b, sizeof b, "<double>%.17g</double>\n", dv);
    enc_puts(e, b);
    return;
  }
  if (!is_simple_value(v) && enc_count_get(e, v) > 1) {
    int id = enc_id_get(e, v);
    if (id >= 0) {
      enc_indent(e);
      char ib[64];
      snprintf(ib, sizeof ib, "<object idref=\"%d\"/>\n", id);
      enc_puts(e, ib);
      return;
    }
    int nid = e->id_seq++;
    enc_id_set(e, v, nid);
    e->emit_id = nid;
  }
  enc_object(e, v);
}

/* ------------------------------------------------------------ XMLEncoder */

void jc_xenc_init(int64_t o, int64_t out) {
  bean_encoder *e = enc_ensure(o);
  e->out = out;
  e->declaration = 1;
  e->charset = str_cstr("UTF-8");
  e->indentation = 0;
  e->wrote_header = 0;
  e->closed = 0;
  e->emit_id = -1;
}
void jc_xenc_init_full(int64_t o, int64_t out, int64_t charset, int32_t declaration, int32_t indentation) {
  jc_xenc_init(o, out);
  bean_encoder *e = enc_of(o);
  e->charset = charset;
  e->declaration = declaration != 0;
  e->indentation = indentation;
}
void jc_xenc_setOwner(int64_t o, int64_t owner) { enc_ensure(o)->owner = owner; }
int64_t jc_xenc_getOwner(int64_t o) { return enc_of(o)->owner; }

static void enc_preamble(bean_encoder *e) {
  if (e->wrote_header) return;
  e->wrote_header = 1;
  if (e->declaration) {
    enc_puts(e, "<?xml version=\"1.0\" encoding=\"");
    enc_escape(e, e->charset ? to_utf8(e->charset) : "UTF-8");
    enc_puts(e, "\"?>\n");
  }
  enc_puts(e, "<java version=\"");
  const char *ver = "1.8.0";
  enc_escape(e, ver);
  enc_puts(e, "\" class=\"java.beans.XMLDecoder\">\n");
}

void jc_xenc_writeObject(int64_t o, int64_t obj) {
  bean_encoder *e = enc_ensure(o);
  if (e->closed) return;
  enc_preamble(e);
  enc_count_reset(e);
  enc_count_value(e, obj, 0);
  e->depth = 1;
  enc_value(e, obj, 0);
  enc_flush_buffer(e);
}
void jc_xenc_writeStatement(int64_t o, int64_t st) {
  bean_encoder *e = enc_ensure(o);
  if (e->closed) return;
  if (st == 0) return;
  bean_statement *s = stmt_of(st);
  enc_preamble(e);
  e->depth = 1;
  if (s->target != 0 && !jc_is_class_object(s->target)) {
    enc_indent(e);
    char cbuf[512];
    dotted_class_name(jc_class_of(s->target), cbuf, sizeof cbuf);
    enc_puts(e, "<object class=\"");
    enc_escape(e, cbuf);
    enc_puts(e, "\">\n");
    e->depth++;
    enc_indent(e);
    enc_puts(e, "<void method=\"");
    enc_escape_obj(e, s->method_name);
    enc_puts(e, "\">\n");
    e->depth++;
    int32_t n = array_len(s->args);
    for (int32_t i = 0; i < n; i++) enc_value(e, array_get(s->args, i), 0);
    e->depth--;
    enc_indent(e);
    enc_puts(e, "</void>\n");
    e->depth--;
    enc_indent(e);
    enc_puts(e, "</object>\n");
  } else {
    enc_value(e, s->target, 0);
  }
  enc_flush_buffer(e);
}
void jc_xenc_writeExpression(int64_t o, int64_t expr) {
  bean_encoder *e = enc_ensure(o);
  if (e->closed) return;
  if (expr == 0) return;
  /* Execute the expression and encode the resulting value if it is fully
     bound; otherwise emit its statement form. */
  bean_statement *s = stmt_of(expr);
  if (!s->unbound && s->has_value) {
    enc_preamble(e);
    e->depth = 1;
    enc_value(e, s->value, 0);
    enc_flush_buffer(e);
    return;
  }
  jc_xenc_writeStatement(o, expr);
}
void jc_xenc_flush(int64_t o) {
  bean_encoder *e = enc_ensure(o);
  enc_flush_buffer(e);
  if (e->out != 0) jc_os_flush(e->out);
}
void jc_xenc_close(int64_t o) {
  bean_encoder *e = enc_ensure(o);
  if (e->closed) return;
  enc_preamble(e);
  enc_puts(e, "</java>\n");
  enc_flush_buffer(e);
  if (e->out != 0) {
    jc_os_flush(e->out);
    jc_os_close(e->out);
  }
  e->closed = 1;
}

/* Persistence delegate writeObject */
void jc_dpd_write(int64_t del, int64_t obj, int64_t enc) {
  (void)del; (void)obj; (void)enc;
}
void jc_pdleg_dispatch_write(int64_t del, int64_t obj, int64_t enc) {
  if (del == 0 || obj == 0 || enc == 0) return;
  /* A user subclass overriding writeObject is invoked through reflection;
     otherwise fall back to the default property encoder. */
  int64_t m = find_method_obj(jc_class_of(del), "writeObject", 2, 0);
  if (m != 0) {
    int64_t args = new_object_array(2);
    array_set(args, 0, obj);
    array_set(args, 1, enc);
    invoke_method(m, del, args);
    return;
  }
  bean_encoder *e = enc_ensure(enc);
  int64_t im = find_method_obj(jc_class_of(del), "instantiate", 2, 0);
  if (im != 0) {
    int64_t args = new_object_array(2);
    array_set(args, 0, obj);
    array_set(args, 1, enc);
    int64_t expr = invoke_method(im, del, args);
    if (expr != 0) {
      int64_t newv = 0;
      int64_t gm = find_method_obj(jc_class_of(expr), "getValue", 0, 0);
      if (gm) newv = invoke_method(gm, expr, new_object_array(0));
      else newv = stmt_of(expr)->value;
      int64_t initm = find_method_obj(jc_class_of(del), "initialize", 4, 0);
      if (initm) {
        int64_t ia = new_object_array(4);
        array_set(ia, 0, (int64_t)(intptr_t)jc_class_of(obj));
        array_set(ia, 1, obj);
        array_set(ia, 2, newv);
        array_set(ia, 3, enc);
        invoke_method(initm, del, ia);
      }
      if (newv != 0 && newv != obj) {
        enc_preamble(e);
        e->depth = 1;
        enc_value(e, newv, 0);
        enc_flush_buffer(e);
        return;
      }
    }
  }
  enc_preamble(e);
  e->depth = 1;
  enc_value(e, obj, 0);
  enc_flush_buffer(e);
}

/* ------------------------------------------------------------ XMLDecoder */

typedef struct bean_xnode {
  char *name;
  int is_text;
  char *text;
  char **anames;
  char **avals;
  int32_t nattr;
  struct bean_xnode **children;
  int32_t nchild, ccap;
} bean_xnode;

static bean_xnode *xn_new(const char *name, int is_text) {
  bean_xnode *n = (bean_xnode *)GC_MALLOC(sizeof(bean_xnode));
  memset(n, 0, sizeof(*n));
  n->name = dup_c(name ? name : "");
  n->is_text = is_text;
  return n;
}
static void xn_add(bean_xnode *p, bean_xnode *c) {
  if (p->nchild == p->ccap) {
    int32_t nc = p->ccap ? p->ccap * 2 : 4;
    bean_xnode **arr = (bean_xnode **)GC_MALLOC(sizeof(bean_xnode *) * (size_t)nc);
    if (p->nchild > 0) memcpy(arr, p->children, sizeof(bean_xnode *) * (size_t)p->nchild);
    p->children = arr;
    p->ccap = nc;
  }
  p->children[p->nchild++] = c;
}
static void xn_attr(bean_xnode *n, const char *name, const char *val) {
  int32_t na = n->nattr + 1;
  char **an = (char **)GC_MALLOC(sizeof(char *) * (size_t)na);
  char **av = (char **)GC_MALLOC(sizeof(char *) * (size_t)na);
  if (n->nattr > 0) {
    memcpy(an, n->anames, sizeof(char *) * (size_t)n->nattr);
    memcpy(av, n->avals, sizeof(char *) * (size_t)n->nattr);
  }
  an[n->nattr] = dup_c(name);
  av[n->nattr] = dup_c(val ? val : "");
  n->anames = an;
  n->avals = av;
  n->nattr++;
}
static const char *xn_get(bean_xnode *n, const char *name) {
  if (!n) return NULL;
  for (int32_t i = 0; i < n->nattr; i++) {
    if (strcmp(n->anames[i], name) == 0) return n->avals[i];
  }
  return NULL;
}

/* Decode XML character/entity references into a new C string. */
static char *xml_decode_entities(const char *s, size_t n) {
  char *out = (char *)GC_MALLOC(n * 4 + 1);
  size_t o = 0;
  for (size_t i = 0; i < n;) {
    if (s[i] == '&') {
      if (i + 3 < n && strncmp(s + i, "&lt;", 4) == 0) { out[o++] = '<'; i += 4; continue; }
      if (i + 3 < n && strncmp(s + i, "&gt;", 4) == 0) { out[o++] = '>'; i += 4; continue; }
      if (i + 4 < n && strncmp(s + i, "&amp;", 5) == 0) { out[o++] = '&'; i += 5; continue; }
      if (i + 5 < n && strncmp(s + i, "&quot;", 6) == 0) { out[o++] = '"'; i += 6; continue; }
      if (i + 5 < n && strncmp(s + i, "&apos;", 6) == 0) { out[o++] = '\''; i += 6; continue; }
      if (i + 1 < n && s[i + 1] == '#') {
        size_t j = i + 2;
        int base = 10;
        if (j < n && (s[j] == 'x' || s[j] == 'X')) { base = 16; j++; }
        unsigned long cp = 0;
        while (j < n && s[j] != ';') {
          char c = s[j];
          int d = -1;
          if (c >= '0' && c <= '9') d = c - '0';
          else if (base == 16 && c >= 'a' && c <= 'f') d = 10 + c - 'a';
          else if (base == 16 && c >= 'A' && c <= 'F') d = 10 + c - 'A';
          if (d < 0) break;
          cp = cp * (unsigned long)base + (unsigned long)d;
          j++;
        }
        if (j < n && s[j] == ';') {
          i = j + 1;
          if (cp < 0x80) out[o++] = (char)cp;
          else if (cp < 0x800) {
            out[o++] = (char)(0xC0 | (cp >> 6));
            out[o++] = (char)(0x80 | (cp & 0x3F));
          } else if (cp < 0x10000) {
            out[o++] = (char)(0xE0 | (cp >> 12));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
          } else {
            out[o++] = (char)(0xF0 | (cp >> 18));
            out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
          }
          continue;
        }
      }
    }
    out[o++] = s[i++];
  }
  out[o] = 0;
  return out;
}

typedef struct xp_ctx { const char *p; const char *end; } xp_ctx;

static void xp_ws(xp_ctx *c) {
  while (c->p < c->end && isspace((unsigned char)*c->p)) c->p++;
}
static int xp_namechar(char ch) {
  return isalnum((unsigned char)ch) || ch == '_' || ch == '-' || ch == ':' || ch == '.' || ch == '$';
}
static char *xp_name(xp_ctx *c) {
  const char *s = c->p;
  while (c->p < c->end && xp_namechar(*c->p)) c->p++;
  size_t n = (size_t)(c->p - s);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, s, n);
  out[n] = 0;
  return out;
}
static void xp_skip_misc(xp_ctx *c) {
  for (;;) {
    xp_ws(c);
    if (c->p + 1 >= c->end) return;
    if (*c->p != '<') return;
    if (c->p + 3 < c->end && strncmp(c->p, "<!--", 4) == 0) {
      const char *e = strstr(c->p + 4, "-->");
      c->p = e ? e + 3 : c->end;
      continue;
    }
    if (c->p + 1 < c->end && c->p[1] == '?') {
      const char *e = strstr(c->p + 2, "?>");
      c->p = e ? e + 2 : c->end;
      continue;
    }
    if (c->p + 8 < c->end && strncmp(c->p, "<!DOCTYPE", 9) == 0) {
      int depth = 0;
      while (c->p < c->end) {
        if (*c->p == '[') depth++;
        else if (*c->p == ']') depth--;
        else if (*c->p == '>' && depth <= 0) { c->p++; break; }
        c->p++;
      }
      continue;
    }
    if (c->p + 4 < c->end && strncmp(c->p, "<![CDATA[", 9) == 0) return;
    return;
  }
}
static bean_xnode *xp_element(xp_ctx *c);
static char *xp_attrval(xp_ctx *c) {
  if (c->p >= c->end) return dup_c("");
  char q = *c->p++;
  const char *s = c->p;
  while (c->p < c->end && *c->p != q) c->p++;
  size_t n = (size_t)(c->p - s);
  if (c->p < c->end) c->p++;
  return xml_decode_entities(s, n);
}
static bean_xnode *xp_element(xp_ctx *c) {
  xp_skip_misc(c);
  if (c->p >= c->end || *c->p != '<') return NULL;
  if (c->p + 1 < c->end && c->p[1] == '/') {
    const char *e = strchr(c->p, '>');
    c->p = e ? e + 1 : c->end;
    return NULL;
  }
  c->p++;
  char *name = xp_name(c);
  bean_xnode *n = xn_new(name, 0);
  for (;;) {
    xp_ws(c);
    if (c->p >= c->end) break;
    if (c->p + 1 < c->end && c->p[0] == '/' && c->p[1] == '>') { c->p += 2; return n; }
    if (*c->p == '>') { c->p++; break; }
    char *an = xp_name(c);
    if (!*an) { c->p++; continue; }
    xp_ws(c);
    if (c->p < c->end && *c->p == '=') { c->p++; xp_ws(c); }
    char *av = (c->p < c->end && (*c->p == '"' || *c->p == '\'')) ? xp_attrval(c) : dup_c("");
    xn_attr(n, an, av);
  }
  /* children and text */
  while (c->p < c->end) {
    if (*c->p == '<') {
      if (c->p + 1 < c->end && c->p[1] == '/') {
        const char *e = strchr(c->p, '>');
        c->p = e ? e + 1 : c->end;
        break;
      }
      if (c->p + 3 < c->end && strncmp(c->p, "<!--", 4) == 0) {
        const char *e = strstr(c->p + 4, "-->");
        c->p = e ? e + 3 : c->end;
        continue;
      }
      if (c->p + 8 < c->end && strncmp(c->p, "<![CDATA[", 9) == 0) {
        c->p += 9;
        const char *s = c->p;
        const char *e = strstr(c->p, "]]>");
        size_t nlen = e ? (size_t)(e - s) : (size_t)(c->end - s);
        bean_xnode *t = xn_new("#text", 1);
        t->text = (char *)GC_MALLOC(nlen + 1);
        memcpy(t->text, s, nlen);
        t->text[nlen] = 0;
        xn_add(n, t);
        c->p = e ? e + 3 : c->end;
        continue;
      }
      if (c->p + 1 < c->end && c->p[1] == '?') {
        const char *e = strstr(c->p + 2, "?>");
        c->p = e ? e + 2 : c->end;
        continue;
      }
      bean_xnode *child = xp_element(c);
      if (child) xn_add(n, child);
    } else {
      const char *s = c->p;
      while (c->p < c->end && *c->p != '<') c->p++;
      size_t nlen = (size_t)(c->p - s);
      bean_xnode *t = xn_new("#text", 1);
      t->text = xml_decode_entities(s, nlen);
      xn_add(n, t);
    }
  }
  return n;
}

static void xn_collect_text(bean_xnode *n, int64_t sb) {
  for (int32_t i = 0; i < n->nchild; i++) {
    bean_xnode *c = n->children[i];
    if (c->is_text) jc_sb_append_str(sb, str_cstr(c->text));
    else xn_collect_text(c, sb);
  }
}
static char *xn_text(bean_xnode *n) {
  int64_t sb = jc_sb_new();
  xn_collect_text(n, sb);
  int64_t s = jc_sb_to_string(sb);
  return to_utf8(s);
}

typedef struct bean_id_entry { char *id; int64_t obj; } bean_id_entry;
typedef struct bean_decoder {
  int64_t owner;
  int64_t exception_listener;
  int64_t class_loader;
  char *xml;
  bean_xnode *root;
  bean_xnode **items;
  int32_t nitems, index;
  bean_id_entry *ids;
  int32_t nids, capids;
  int32_t closed;
  int32_t decoded_all;
  int64_t *results;
  int32_t nresults, rcap;
} bean_decoder;

static bean_decoder *dec_of(int64_t o) {
  bean_decoder *d = (bean_decoder *)state_of(o);
  if (!d) jc_throw_null();
  return d;
}
static bean_decoder *dec_ensure(int64_t o) {
  return (bean_decoder *)ensure_state(o, sizeof(bean_decoder));
}

static char *read_stream_all(int64_t stream, size_t *outlen) {
  int64_t bytes = jc_is_read_all_bytes(stream);
  if (bytes == 0) { *outlen = 0; return dup_c(""); }
  jc_array *a = (jc_array *)(intptr_t)bytes;
  char *buf = (char *)GC_MALLOC((size_t)a->length + 1);
  if (a->length > 0) memcpy(buf, a->data, (size_t)a->length);
  buf[a->length] = 0;
  *outlen = (size_t)a->length;
  return buf;
}
static char *read_reader_all(int64_t reader, size_t *outlen) {
  size_t cap = 256, len = 0;
  char *buf = (char *)GC_MALLOC(cap);
  for (;;) {
    int32_t c = jc_reader_read1(reader);
    if (c < 0) break;
    if (len + 4 >= cap) {
      cap *= 2;
      char *nb = (char *)GC_MALLOC(cap);
      memcpy(nb, buf, len);
      buf = nb;
    }
    if (c < 0x80) buf[len++] = (char)c;
    else if (c < 0x800) {
      buf[len++] = (char)(0xC0 | (c >> 6));
      buf[len++] = (char)(0x80 | (c & 0x3F));
    } else {
      buf[len++] = (char)(0xE0 | (c >> 12));
      buf[len++] = (char)(0x80 | ((c >> 6) & 0x3F));
      buf[len++] = (char)(0x80 | (c & 0x3F));
    }
  }
  buf[len] = 0;
  *outlen = len;
  return buf;
}
static char *read_file_all(const char *path, size_t *outlen) {
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) { *outlen = 0; return dup_c(""); }
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *buf = (char *)GC_MALLOC((size_t)sz + 1);
  size_t n = fread(buf, 1, (size_t)sz, f);
  fclose(f);
  buf[n] = 0;
  *outlen = n;
  return buf;
}

static void dec_parse(bean_decoder *d) {
  if (d->root != NULL) return;
  xp_ctx c = {d->xml ? d->xml : "", (d->xml ? d->xml : "") + (d->xml ? strlen(d->xml) : 0)};
  d->root = xp_element(&c);
  if (!d->root) return;
  /* Collect the root's element children (typically <object>, <array>, ...). */
  int32_t count = 0;
  for (int32_t i = 0; i < d->root->nchild; i++)
    if (!d->root->children[i]->is_text) count++;
  d->items = (bean_xnode **)GC_MALLOC(sizeof(bean_xnode *) * (size_t)(count > 0 ? count : 1));
  for (int32_t i = 0; i < d->root->nchild; i++) {
    bean_xnode *ch = d->root->children[i];
    if (!ch->is_text) d->items[d->nitems++] = ch;
  }
}

static void dec_init_common(int64_t o, int64_t owner, int64_t listener, int64_t loader, char *xml) {
  bean_decoder *d = dec_ensure(o);
  d->owner = owner;
  d->exception_listener = listener;
  d->class_loader = loader;
  d->xml = xml;
  d->root = NULL;
  d->index = 0;
  dec_parse(d);
}
void jc_xdec_init_stream(int64_t o, int64_t stream) {
  size_t len = 0;
  char *xml = read_stream_all(stream, &len);
  dec_init_common(o, 0, 0, 0, xml);
}
void jc_xdec_init_stream_owner(int64_t o, int64_t stream, int64_t owner) {
  size_t len = 0;
  char *xml = read_stream_all(stream, &len);
  dec_init_common(o, owner, 0, 0, xml);
}
void jc_xdec_init_stream_owner_listener(int64_t o, int64_t stream, int64_t owner, int64_t listener) {
  size_t len = 0;
  char *xml = read_stream_all(stream, &len);
  dec_init_common(o, owner, listener, 0, xml);
}
void jc_xdec_init_stream_full(int64_t o, int64_t stream, int64_t owner, int64_t listener, int64_t loader) {
  size_t len = 0;
  char *xml = read_stream_all(stream, &len);
  dec_init_common(o, owner, listener, loader, xml);
}
void jc_xdec_init_source(int64_t o, int64_t source) {
  char *xml = dup_c("");
  size_t len = 0;
  if (source != 0) {
    /* InputSource state layout mirrored from jc_xml.c. */
    int64_t *is = (int64_t *)state_of(source);
    int64_t stream = is ? is[3] : 0;
    int64_t reader = is ? is[4] : 0;
    int64_t sys = is ? is[1] : 0;
    if (stream != 0) xml = read_stream_all(stream, &len);
    else if (reader != 0) xml = read_reader_all(reader, &len);
    else if (sys != 0) {
      char *path = to_utf8(sys);
      if (strncmp(path, "file:", 5) == 0) path += 5;
      xml = read_file_all(path, &len);
    }
  }
  dec_init_common(o, 0, 0, 0, xml);
}
void jc_xdec_close(int64_t o) {
  bean_decoder *d = dec_ensure(o);
  d->closed = 1;
}
void jc_xdec_setExceptionListener(int64_t o, int64_t l) { dec_ensure(o)->exception_listener = l; }
int64_t jc_xdec_getExceptionListener(int64_t o) { return dec_of(o)->exception_listener; }
void jc_xdec_setOwner(int64_t o, int64_t v) { dec_ensure(o)->owner = v; }
int64_t jc_xdec_getOwner(int64_t o) { return dec_of(o)->owner; }

static int64_t dec_lookup_id(bean_decoder *d, const char *id) {
  if (!id) return 0;
  for (int32_t i = 0; i < d->nids; i++) {
    if (strcmp(d->ids[i].id, id) == 0) return d->ids[i].obj;
  }
  return 0;
}
static void dec_register_id(bean_decoder *d, const char *id, int64_t obj) {
  if (!id || !*id) return;
  for (int32_t i = 0; i < d->nids; i++) {
    if (strcmp(d->ids[i].id, id) == 0) { d->ids[i].obj = obj; return; }
  }
  if (d->nids == d->capids) {
    int32_t nc = d->capids ? d->capids * 2 : 8;
    bean_id_entry *ni = (bean_id_entry *)GC_MALLOC(sizeof(bean_id_entry) * (size_t)nc);
    if (d->nids > 0) memcpy(ni, d->ids, sizeof(bean_id_entry) * (size_t)d->nids);
    d->ids = ni;
    d->capids = nc;
  }
  d->ids[d->nids].id = dup_c(id);
  d->ids[d->nids].obj = obj;
  d->nids++;
}

static int64_t dec_decode(bean_decoder *d, bean_xnode *n);
static void dec_report(bean_decoder *d, int64_t exc) {
  if (!d->exception_listener || !exc) return;
  int64_t args = new_object_array(1);
  array_set(args, 0, exc);
  int32_t ok = 0;
  invoke_general(d->exception_listener, "exceptionThrown", args, &ok);
}
static int64_t dec_this(bean_decoder *d) {
  /* owner object is referenced via the special idref "owner"? Not standard. */
  return d->owner;
}

static int is_primitive_name(const char *n) {
  return strcmp(n, "int") == 0 || strcmp(n, "long") == 0 || strcmp(n, "short") == 0 ||
         strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 || strcmp(n, "boolean") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0;
}
static jc_class *class_for_xml_name(const char *name, bean_decoder *d) {
  if (!name || !*name) return NULL;
  char buf[512];
  size_t n = strlen(name);
  if (n >= sizeof buf) n = sizeof buf - 1;
  if (strcmp(name, "int") == 0) return jc_class_for_name("int");
  if (strcmp(name, "long") == 0) return jc_class_for_name("long");
  if (strcmp(name, "short") == 0) return jc_class_for_name("short");
  if (strcmp(name, "byte") == 0) return jc_class_for_name("byte");
  if (strcmp(name, "char") == 0) return jc_class_for_name("char");
  if (strcmp(name, "boolean") == 0) return jc_class_for_name("boolean");
  if (strcmp(name, "float") == 0) return jc_class_for_name("float");
  if (strcmp(name, "double") == 0) return jc_class_for_name("double");
  if (strcmp(name, "string") == 0) return jc_class_for_name("java/lang/String");
  if (name[0] == '[') {
    memcpy(buf, name, n);
    buf[n] = 0;
    for (size_t i = 0; i < n; i++) if (buf[i] == '.') buf[i] = '/';
    return jc_class_for_name(buf);
  }
  memcpy(buf, name, n);
  buf[n] = 0;
  for (size_t i = 0; i < n; i++) if (buf[i] == '.') buf[i] = '/';
  jc_class *k = jc_class_for_name(buf);
  if (k) return k;
  if (d && d->class_loader) {
    int64_t s = str_cstr(name);
    k = (jc_class *)(intptr_t)jc_reflect_forName_init(s, 1, d->class_loader);
  } else {
    int64_t s = str_cstr(name);
    k = (jc_class *)(intptr_t)jc_reflect_forName(s);
  }
  return k;
}

/* decode the list of element children of a node as arguments */
static int64_t dec_args(bean_decoder *d, bean_xnode *n) {
  int32_t count = 0;
  for (int32_t i = 0; i < n->nchild; i++) {
    bean_xnode *ch = n->children[i];
    if (!ch->is_text) count++;
  }
  int64_t args = new_object_array(count);
  int32_t k = 0;
  for (int32_t i = 0; i < n->nchild; i++) {
    bean_xnode *ch = n->children[i];
    if (ch->is_text) continue;
    if (strcmp(ch->name, "void") == 0) continue;
    array_set(args, k++, dec_decode(d, ch));
  }
  return args;
}

static void dec_apply_void(bean_decoder *d, int64_t target, bean_xnode *n) {
  const char *prop = xn_get(n, "property");
  const char *method = xn_get(n, "method");
  const char *index = xn_get(n, "index");
  const char *field = xn_get(n, "field");
  if (target == 0) return;
  int ok = 0;
  if (prop) {
    /* setter name: set + capitalized property */
    char setter[256];
    size_t pl = strlen(prop);
    if (pl > 240) pl = 240;
    snprintf(setter, sizeof setter, "set%c%.*s", toupper((unsigned char)prop[0]), (int)(pl > 1 ? pl - 1 : 0), prop + (pl > 0 ? 1 : 0));
    int64_t args = new_object_array(1);
    int64_t val = dec_args(d, n);
    int32_t argc = array_len(val);
    array_set(args, 0, argc > 0 ? array_get(val, 0) : 0);
    invoke_general(target, setter, args, &ok);
    return;
  }
  if (index) {
    int32_t idx = atoi(index);
    int64_t val = dec_args(d, n);
    int64_t arg = array_len(val) > 0 ? array_get(val, 0) : 0;
    jc_class *k = jc_class_of(target);
    if (k && k->kind == JC_KIND_ARRAY) {
      jc_reflect_array_set(target, idx, arg);
      return;
    }
    int64_t args = new_object_array(2);
    array_set(args, 0, boxed_int(idx));
    array_set(args, 1, arg);
    invoke_general(target, "set", args, &ok);
    return;
  }
  if (field) {
    /* <void field="name"> value </void> assigns a field; rarely needed */
    return;
  }
  if (method) {
    int64_t args = dec_args(d, n);
    invoke_general(target, method, args, &ok);
  }
}

static int64_t dec_decode(bean_decoder *d, bean_xnode *n) {
  if (!n) return 0;
  if (n->is_text) return str_cstr(n->text);
  const char *tag = n->name;
  if (strcmp(tag, "null") == 0) return 0;
  if (strcmp(tag, "string") == 0) {
    char *t = xn_text(n);
    return str_cstr(t ? t : "");
  }
  if (strcmp(tag, "boolean") == 0) {
    char *t = xn_text(n);
    return boxed_boolean(t && strcmp(t, "true") == 0);
  }
  if (strcmp(tag, "byte") == 0) { char *t = xn_text(n); return boxed_byte(atoi(t)); }
  if (strcmp(tag, "short") == 0) { char *t = xn_text(n); return boxed_short(atoi(t)); }
  if (strcmp(tag, "int") == 0) { char *t = xn_text(n); return boxed_int(atoi(t)); }
  if (strcmp(tag, "long") == 0) { char *t = xn_text(n); return boxed_long(strtoll(t, NULL, 10)); }
  if (strcmp(tag, "float") == 0) {
    char *t = xn_text(n);
    return boxed_float(jc_float_parse(str_cstr(t)));
  }
  if (strcmp(tag, "double") == 0) {
    char *t = xn_text(n);
    return boxed_double(jc_double_parse(str_cstr(t)));
  }
  if (strcmp(tag, "char") == 0) {
    char *t = xn_text(n);
    if (t && strncmp(t, "\\u", 2) == 0) return boxed_char((int32_t)strtol(t + 2, NULL, 16));
    return boxed_char(t && *t ? (unsigned char)t[0] : 0);
  }
  if (strcmp(tag, "class") == 0) {
    char *t = xn_text(n);
    jc_class *k = class_for_xml_name(t, d);
    return k ? (int64_t)(intptr_t)k : 0;
  }
  if (strcmp(tag, "array") == 0) {
    const char *cls = xn_get(n, "class");
    const char *len = xn_get(n, "length");
    int32_t count = len ? atoi(len) : 0;
    jc_class *comp = class_for_xml_name(cls, d);
    if (!comp) return 0;
    jc_class *arrk = NULL;
    if (is_primitive_name(comp->name)) {
      char an[8] = {'[', 0, 0, 0};
      const char *pn = comp->name;
      if (strcmp(pn, "int") == 0) an[1] = 'I';
      else if (strcmp(pn, "long") == 0) an[1] = 'J';
      else if (strcmp(pn, "short") == 0) an[1] = 'S';
      else if (strcmp(pn, "byte") == 0) an[1] = 'B';
      else if (strcmp(pn, "char") == 0) an[1] = 'C';
      else if (strcmp(pn, "boolean") == 0) an[1] = 'Z';
      else if (strcmp(pn, "float") == 0) an[1] = 'F';
      else if (strcmp(pn, "double") == 0) an[1] = 'D';
      arrk = jc_class_for_name(an);
    } else {
      char an[512];
      snprintf(an, sizeof an, "[L%s;", comp->name);
      arrk = jc_class_for_name(an);
    }
    if (!arrk) return 0;
    int32_t elem = 8;
    if (strcmp(comp->name, "long") == 0 || strcmp(comp->name, "double") == 0) elem = 8;
    else if (strcmp(comp->name, "int") == 0 || strcmp(comp->name, "float") == 0) elem = 4;
    else if (strcmp(comp->name, "short") == 0 || strcmp(comp->name, "char") == 0) elem = 2;
    else if (strcmp(comp->name, "byte") == 0 || strcmp(comp->name, "boolean") == 0) elem = 1;
    int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, elem);
    for (int32_t i = 0; i < n->nchild; i++) {
      bean_xnode *ch = n->children[i];
      if (ch->is_text) continue;
      if (strcmp(ch->name, "void") == 0) dec_apply_void(d, arr, ch);
    }
    const char *aid = xn_get(n, "id");
    if (aid) dec_register_id(d, aid, arr);
    return arr;
  }
  if (strcmp(tag, "object") == 0) {
    const char *idref = xn_get(n, "idref");
    if (idref) return dec_lookup_id(d, idref);
    const char *clsname = xn_get(n, "class");
    const char *method = xn_get(n, "method");
    const char *field = xn_get(n, "field");
    jc_class *cls = clsname ? class_for_xml_name(clsname, d) : NULL;
    int64_t result = 0;
    if (field && cls) {
      int64_t v = 0;
      if (jc_reflect_static_field_value(cls, field, NULL, &v)) result = v;
    } else if (method) {
      if (strcmp(method, "new") == 0) {
        int64_t args = dec_args(d, n);
        result = new_instance_args(cls, args);
      } else if (strcmp(method, "newInstance") == 0) {
        int64_t out = 0;
        if (cls && jc_reflect_new_instance_noarg(cls, &out)) result = out;
      } else {
        int64_t args = dec_args(d, n);
        if (cls) {
          int32_t ok = 0;
          result = invoke_general((int64_t)(intptr_t)cls, method, args, &ok);
        }
      }
    } else if (cls) {
      if (cls->name[0] && (strcmp(cls->name, "java/util/ArrayList") == 0 ||
          strcmp(cls->name, "java/util/LinkedList") == 0 ||
          strcmp(cls->name, "java/util/HashSet") == 0 ||
          strcmp(cls->name, "java/util/LinkedHashSet") == 0 ||
          strcmp(cls->name, "java/util/HashMap") == 0 ||
          strcmp(cls->name, "java/util/LinkedHashMap") == 0)) {
        result = new_instance_args(cls, new_object_array(0));
      } else {
        int64_t out = 0;
        if (!jc_reflect_new_instance_noarg(cls, &out)) {
          /* Fall back to allocating the object without running a ctor for
             types with only parameterized constructors. */
          out = (int64_t)(intptr_t)jc_alloc(cls);
        }
        result = out;
      }
    }
    const char *id = xn_get(n, "id");
    if (id) dec_register_id(d, id, result);
    for (int32_t i = 0; i < n->nchild; i++) {
      bean_xnode *ch = n->children[i];
      if (ch->is_text) continue;
      if (strcmp(ch->name, "void") == 0) dec_apply_void(d, result, ch);
    }
    return result;
  }
  if (strcmp(tag, "void") == 0 || strcmp(tag, "java") == 0) {
    for (int32_t i = 0; i < n->nchild; i++) {
      bean_xnode *ch = n->children[i];
      if (!ch->is_text) dec_decode(d, ch);
    }
    return 0;
  }
  return 0;
}

typedef struct dec_call_ctx { bean_decoder *d; bean_xnode *n; int64_t result; } dec_call_ctx;
static void dec_call_thunk(int64_t p) {
  dec_call_ctx *ctx = (dec_call_ctx *)(intptr_t)p;
  ctx->result = dec_decode(ctx->d, ctx->n);
}
int64_t jc_xdec_readObject(int64_t o) {
  bean_decoder *d = dec_of(o);
  if (d->root == NULL) dec_parse(d);
  if (!d->decoded_all) {
    d->decoded_all = 1;
    for (int32_t i = 0; i < d->nitems; i++) {
      dec_call_ctx ctx = {d, d->items[i], 0};
      int64_t exc = jc_catch_call1((void *)dec_call_thunk, (int64_t)(intptr_t)&ctx);
      if (exc) { dec_report(d, exc); continue; }
      if (d->nresults == d->rcap) {
        int32_t nc = d->rcap ? d->rcap * 2 : 8;
        int64_t *nr = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
        if (d->nresults > 0) memcpy(nr, d->results, sizeof(int64_t) * (size_t)d->nresults);
        d->results = nr;
        d->rcap = nc;
      }
      d->results[d->nresults++] = ctx.result;
    }
  }
  if (d->index >= d->nresults) {
    char msg[128];
    snprintf(msg, sizeof msg, "Index %d out of bounds for length %d", d->index, d->nresults);
    jc_throw_class(jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException"), msg);
    return 0;
  }
  return d->results[d->index++];
}
int64_t jc_xdec_createHandler(int64_t owner, int64_t listener, int64_t loader) {
  (void)owner; (void)listener; (void)loader;
  jc_class *k = jc_class_for_name("org/xml/sax/helpers/DefaultHandler");
  if (!k) return 0;
  int64_t out = 0;
  if (jc_reflect_new_instance_noarg(k, &out)) return out;
  return new_obj("org/xml/sax/helpers/DefaultHandler");
}

/* ------------------------------------------------- minimal java.awt support */

typedef struct bean_action_event {
  int64_t source;
  int64_t command;
  int64_t when;
  int32_t id;
  int32_t modifiers;
} bean_action_event;

static bean_action_event *ae_state16(int64_t o) {
  if (o == 0) jc_throw_null();
  void **slot = (void **)((char *)(intptr_t)o + 16);
  if (*slot == NULL) {
    void *p = GC_MALLOC(128);
    memset(p, 0, 128);
    *slot = p;
  }
  return (bean_action_event *)*slot;
}
void jc_ae_init(int64_t o, int64_t source, int32_t id, int64_t cmd) {
  bean_action_event *e = ae_state16(o);
  jc_evt_init(o, source);
  e->source = source; e->id = id; e->command = cmd;
  e->when = 0; e->modifiers = 0;
}
void jc_ae_init_full(int64_t o, int64_t source, int32_t id, int64_t cmd, int64_t when, int32_t mods) {
  bean_action_event *e = ae_state16(o);
  jc_evt_init(o, source);
  e->source = source; e->id = id; e->command = cmd; e->when = when; e->modifiers = mods;
}
int32_t jc_ae_getID(int64_t o) { return ((bean_action_event *)state16_of(o))->id; }
int64_t jc_ae_getActionCommand(int64_t o) { return ((bean_action_event *)state16_of(o))->command; }
int64_t jc_ae_getWhen(int64_t o) { return ((bean_action_event *)state16_of(o))->when; }
int32_t jc_ae_getModifiers(int64_t o) { return ((bean_action_event *)state16_of(o))->modifiers; }

static int64_t bits_of_double_local(double d) {
  int64_t v; memcpy(&v, &d, 8); return v;
}
static double double_of_bits_local(int64_t v) {
  double d; memcpy(&d, &v, 8); return d;
}
void jc_pt_init0(int64_t o) { *(int64_t *)((char *)(intptr_t)o + 8) = 0; *(int64_t *)((char *)(intptr_t)o + 16) = 0; }
void jc_pt_init(int64_t o, int32_t x, int32_t y) { *(int64_t *)((char *)(intptr_t)o + 8) = x; *(int64_t *)((char *)(intptr_t)o + 16) = y; }
int64_t jc_pt_getX(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 8)); }
int64_t jc_pt_getY(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 16)); }
void jc_pt_setLocationDD(int64_t o, int64_t xbits, int64_t ybits) {
  *(int64_t *)((char *)(intptr_t)o + 8) = (int64_t)double_of_bits_local(xbits);
  *(int64_t *)((char *)(intptr_t)o + 16) = (int64_t)double_of_bits_local(ybits);
}
void jc_pt_setLocationII(int64_t o, int32_t x, int32_t y) {
  *(int64_t *)((char *)(intptr_t)o + 8) = x; *(int64_t *)((char *)(intptr_t)o + 16) = y;
}
int64_t jc_pt_toString(int64_t o) {
  char b[128];
  snprintf(b, sizeof b, "java.awt.Point[x=%lld,y=%lld]",
           (long long)*(int64_t *)((char *)(intptr_t)o + 8),
           (long long)*(int64_t *)((char *)(intptr_t)o + 16));
  return str_cstr(b);
}
void jc_dim_init0(int64_t o) { *(int64_t *)((char *)(intptr_t)o + 8) = 0; *(int64_t *)((char *)(intptr_t)o + 16) = 0; }
void jc_dim_init(int64_t o, int32_t w, int32_t h) { *(int64_t *)((char *)(intptr_t)o + 8) = w; *(int64_t *)((char *)(intptr_t)o + 16) = h; }
int64_t jc_dim_getWidth(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 8)); }
int64_t jc_dim_getHeight(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 16)); }
int64_t jc_dim_toString(int64_t o) {
  char b[128];
  snprintf(b, sizeof b, "java.awt.Dimension[width=%lld,height=%lld]",
           (long long)*(int64_t *)((char *)(intptr_t)o + 8),
           (long long)*(int64_t *)((char *)(intptr_t)o + 16));
  return str_cstr(b);
}
void jc_rect_init0(int64_t o) { memset((char *)(intptr_t)o + 8, 0, 32); }
void jc_rect_init(int64_t o, int32_t x, int32_t y, int32_t w, int32_t h) {
  *(int64_t *)((char *)(intptr_t)o + 8) = x;
  *(int64_t *)((char *)(intptr_t)o + 16) = y;
  *(int64_t *)((char *)(intptr_t)o + 24) = w;
  *(int64_t *)((char *)(intptr_t)o + 32) = h;
}
int64_t jc_rect_getX(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 8)); }
int64_t jc_rect_getY(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 16)); }
int64_t jc_rect_getWidth(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 24)); }
int64_t jc_rect_getHeight(int64_t o) { return bits_of_double_local((double)*(int64_t *)((char *)(intptr_t)o + 32)); }
int64_t jc_rect_toString(int64_t o) {
  char b[160];
  snprintf(b, sizeof b, "java.awt.Rectangle[x=%lld,y=%lld,width=%lld,height=%lld]",
           (long long)*(int64_t *)((char *)(intptr_t)o + 8),
           (long long)*(int64_t *)((char *)(intptr_t)o + 16),
           (long long)*(int64_t *)((char *)(intptr_t)o + 24),
           (long long)*(int64_t *)((char *)(intptr_t)o + 32));
  return str_cstr(b);
}

void jc_pdleg_initialize(int64_t cls, int64_t oldv, int64_t newv, int64_t enc) {
  (void)cls; (void)oldv; (void)newv; (void)enc;
}
int32_t jc_pdleg_mutatesTo(int64_t oldv, int64_t newv) { return oldv == newv; }
