/* jdk.dynalink runtime: operation descriptors, call site descriptors,
 * DynamicLinkerFactory/DynamicLinker, GuardedInvocation and helper linkers. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

/* Forward declarations for runtime functions used across this file. */
int64_t jc_dynalink_named_toString(int64_t o);
int32_t jc_dynalink_named_equals(int64_t a, int64_t b);
int64_t jc_dynalink_nsop_toString(int64_t o);
int32_t jc_dynalink_nsop_equals(int64_t a, int64_t b);
int64_t jc_dynalink_csd_toString(int64_t o);
int32_t jc_dynalink_sp_invalidated(int64_t o);
void jc_dynalink_beans_init(int64_t o);
int64_t jc_dynalink_beans_getGuarded(int64_t o, int64_t request, int64_t services);
int64_t jc_dynalink_composite_getGuarded(int64_t o, int64_t req, int64_t svc);
void jc_dynalink_site_initialize(int64_t o, int64_t mh);
void jc_dynalink_site_relink(int64_t o, int64_t guarded, int64_t fallback);
void jc_dynalink_named_init(int64_t o, int64_t base, int64_t name);
void jc_dynalink_nsop_init(int64_t o, int64_t base, int64_t namespaces);
int64_t jc_mh_new_dynalink(int64_t state, const char *desc);

static int64_t dl_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *dl_utf8(int64_t s) {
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
  out[n] = '\0';
  return out;
}

static void dl_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t dl_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t dl_array(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("[Ljava/lang/Object;");
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static int32_t dl_alen(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t dl_aget(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  return ((int64_t *)((char *)arr + sizeof(jc_array)))[i];
}
static void dl_aset(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  ((int64_t *)((char *)arr + sizeof(jc_array)))[i] = v;
}

static int64_t dl_list_new(void) {
  int64_t o = dl_obj("java/util/ArrayList");
  if (o) jc_list_init(o);
  return o;
}
static int64_t dl_set_new(void) {
  int64_t o = dl_obj("java/util/LinkedHashSet");
  if (o) jc_hashset_init(o);
  return o;
}
static int64_t dl_arraylist_from_iterable(int64_t it) {
  int64_t list = dl_list_new();
  if (it) {
    int64_t iter = jc_coll_iterator(it);
    while (jc_iter_hasNext(iter)) jc_list_add(list, jc_iter_next(iter));
  }
  return list;
}

static int64_t dl_invoke_member(int64_t member, int64_t recv, int32_t argc, int64_t *args) {
  int64_t arr = dl_array("[Ljava/lang/Object;", argc);
  for (int32_t i = 0; i < argc; i++) dl_aset(arr, i, args[i]);
  return jc_reflect_method_invoke(member, recv, arr);
}

static int64_t dl_call(int64_t obj, const char *name, const char *desc,
                       int32_t argc, int64_t *args) {
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  if (k == NULL) return 0;
  int64_t m = jc_reflect_method_member(k, name, desc);
  if (m == 0) return 0;
  return dl_invoke_member(m, obj, argc, args);
}

static int64_t dl_call1(int64_t obj, const char *name, const char *desc, int64_t a0) {
  int64_t args[1] = {a0};
  return dl_call(obj, name, desc, 1, args);
}
static int64_t dl_call2(int64_t obj, const char *name, const char *desc, int64_t a0, int64_t a1) {
  int64_t args[2] = {a0, a1};
  return dl_call(obj, name, desc, 2, args);
}
static int64_t dl_call3(int64_t obj, const char *name, const char *desc, int64_t a0, int64_t a1, int64_t a2) {
  int64_t args[3] = {a0, a1, a2};
  return dl_call(obj, name, desc, 3, args);
}

static int32_t dl_is_class(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && k->name != NULL && strcmp(k->name, name) == 0;
}

static int64_t dl_to_string(int64_t o) {
  if (o == 0) return dl_str("null");
  jc_class *k = jc_class_of(o);
  const char *n = k != NULL ? k->name : NULL;
  if (n == NULL) return dl_str("null");
  if (strcmp(n, "java/lang/String") == 0) return o;
  if (strcmp(n, "jdk/dynalink/NamedOperation") == 0) return jc_dynalink_named_toString(o);
  if (strcmp(n, "jdk/dynalink/NamespaceOperation") == 0) return jc_dynalink_nsop_toString(o);
  if (strcmp(n, "jdk/dynalink/CallSiteDescriptor") == 0) return jc_dynalink_csd_toString(o);
  if (strcmp(n, "java/lang/Enum") == 0 || (k != NULL && k->super == jc_class_for_name("java/lang/Enum"))) {
    jc_enum *e = (jc_enum *)(intptr_t)o;
    return e->name ? (int64_t)(intptr_t)e->name : dl_str("");
  }
  return jc_invoke_object_toString(o) ? jc_invoke_object_toString(o) : jc_obj_toString(o);
}

static int32_t dl_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a);
  jc_class *kb = jc_class_of(b);
  if (ka == NULL || kb == NULL || ka != kb) return 0;
  if (ka->name != NULL && strcmp(ka->name, "java/lang/String") == 0) return jc_str_equals(a, b);
  if (ka->name != NULL && strcmp(ka->name, "jdk/dynalink/NamedOperation") == 0)
    return jc_dynalink_named_equals(a, b);
  if (ka->name != NULL && strcmp(ka->name, "jdk/dynalink/NamespaceOperation") == 0)
    return jc_dynalink_nsop_equals(a, b);
  int64_t r = dl_call1(a, "equals", "(Ljava/lang/Object;)Z", b);
  return r != 0;
}

/* --------------------------------------------------------------- enums */

static int64_t g_stdop[5];
static int64_t g_stdns[3];
static int64_t g_cmp[3];

static const char *dl_stdop_names[5] = {"GET", "SET", "REMOVE", "CALL", "NEW"};
static const char *dl_stdns_names[3] = {"PROPERTY", "ELEMENT", "METHOD"};
static const char *dl_cmp_names[3] = {"INDETERMINATE", "TYPE_1_BETTER", "TYPE_2_BETTER"};

static int64_t dl_enum_of(const char *cls, int64_t *cache, const char **names, int32_t n, int32_t idx) {
  if (idx < 0 || idx >= n) idx = 0;
  if (cache[idx] == 0) {
    int64_t o = dl_obj(cls);
    jc_enum_init(o, dl_str(names[idx]), idx);
    cache[idx] = o;
  }
  return cache[idx];
}

int64_t jc_dynalink_stdop_of(int32_t i) {
  return dl_enum_of("jdk/dynalink/StandardOperation", g_stdop, dl_stdop_names, 5, i);
}
int64_t jc_dynalink_stdns_of(int32_t i) {
  return dl_enum_of("jdk/dynalink/StandardNamespace", g_stdns, dl_stdns_names, 3, i);
}
int64_t jc_dynalink_cmp_of(int32_t i) {
  return dl_enum_of("jdk/dynalink/linker/ConversionComparator$Comparison", g_cmp, dl_cmp_names, 3, i);
}

static int64_t dl_enum_values(const char *arrCls, int64_t *cache, const char **names, int32_t n) {
  int64_t arr = dl_array(arrCls, n);
  for (int32_t i = 0; i < n; i++) {
    if (cache[i] == 0) {
      jc_class *k = jc_class_of(dl_array(arrCls, 0));
      const char *cls = "";
      if (k && k->component && k->component->name) cls = k->component->name;
      (void)cls;
    }
    dl_aset(arr, i, cache[i]);
  }
  return arr;
}

static int64_t dl_enum_valueOf(const char *arrCls, int64_t *cache, const char **names, int32_t n,
                               int64_t s, const char *dotName) {
  if (s == 0) dl_throw("java/lang/NullPointerException", "name");
  char *nm = dl_utf8(s);
  for (int32_t i = 0; i < n; i++) {
    if (strcmp(nm, names[i]) == 0) {
      if (cache[i] == 0) {
        const char *cls = dotName;
        (void)arrCls;
        /* cache is filled lazily by callers via jc_dynalink_*_of */
        (void)cls;
      }
      return i;
    }
  }
  char msg[256];
  snprintf(msg, sizeof msg, "No enum constant %s.%s", dotName, nm);
  dl_throw("java/lang/IllegalArgumentException", msg);
  return 0;
}

int64_t jc_dynalink_stdop_values(void) {
  for (int i = 0; i < 5; i++) jc_dynalink_stdop_of(i);
  return dl_enum_values("[Ljdk/dynalink/StandardOperation;", g_stdop, dl_stdop_names, 5);
}
int64_t jc_dynalink_stdop_valueOf(int64_t s) {
  int32_t i = (int32_t)dl_enum_valueOf("", g_stdop, dl_stdop_names, 5, s, "jdk.dynalink.StandardOperation");
  return jc_dynalink_stdop_of(i);
}
int64_t jc_dynalink_stdns_values(void) {
  for (int i = 0; i < 3; i++) jc_dynalink_stdns_of(i);
  return dl_enum_values("[Ljdk/dynalink/StandardNamespace;", g_stdns, dl_stdns_names, 3);
}
int64_t jc_dynalink_stdns_valueOf(int64_t s) {
  int32_t i = (int32_t)dl_enum_valueOf("", g_stdns, dl_stdns_names, 3, s, "jdk.dynalink.StandardNamespace");
  return jc_dynalink_stdns_of(i);
}
int64_t jc_dynalink_cmp_values(void) {
  for (int i = 0; i < 3; i++) jc_dynalink_cmp_of(i);
  return dl_enum_values("[Ljdk/dynalink/linker/ConversionComparator$Comparison;", g_cmp, dl_cmp_names, 3);
}
int64_t jc_dynalink_cmp_valueOf(int64_t s) {
  int32_t i = (int32_t)dl_enum_valueOf("", g_cmp, dl_cmp_names, 3, s, "jdk.dynalink.linker.ConversionComparator.Comparison");
  return jc_dynalink_cmp_of(i);
}

int64_t jc_dynalink_const_string(int32_t idx) {
  (void)idx;
  return dl_str("dynalink.getLookup");
}

/* ---------------------------------------------------------- operations */

int64_t jc_dynalink_op_withNamespace(int64_t op, int64_t ns) {
  if (op == 0) dl_throw("java/lang/NullPointerException", "baseOperation");
  int64_t arr = dl_array("[Ljdk/dynalink/Namespace;", 1);
  dl_aset(arr, 0, ns);
  int64_t out = dl_obj("jdk/dynalink/NamespaceOperation");
  jc_dynalink_nsop_init(out, op, arr);
  return out;
}

int64_t jc_dynalink_op_withNamespaces(int64_t op, int64_t arr) {
  if (op == 0) dl_throw("java/lang/NullPointerException", "baseOperation");
  int64_t out = dl_obj("jdk/dynalink/NamespaceOperation");
  jc_dynalink_nsop_init(out, op, arr);
  return out;
}

int64_t jc_dynalink_op_named(int64_t op, int64_t name) {
  if (op == 0) dl_throw("java/lang/NullPointerException", "baseOperation");
  int64_t out = dl_obj("jdk/dynalink/NamedOperation");
  jc_dynalink_named_init(out, op, name);
  return out;
}

void jc_dynalink_named_init(int64_t o, int64_t base, int64_t name) {
  if (o == 0) jc_throw_null();
  if (base == 0) dl_throw("java/lang/NullPointerException", "baseOperation");
  /* NamedOperation over another NamedOperation is invalid in JDK. */
  if (dl_is_class(base, "jdk/dynalink/NamedOperation"))
    dl_throw("java/lang/IllegalArgumentException", "NamedOperation cannot be nested");
  *(int64_t *)((char *)(intptr_t)o + 8) = base;
  *(int64_t *)((char *)(intptr_t)o + 16) = name;
}

int64_t jc_dynalink_named_getBaseOperation(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_dynalink_named_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
int64_t jc_dynalink_named_changeName(int64_t o, int64_t name) {
  if (o == 0) jc_throw_null();
  return jc_dynalink_op_named(*(int64_t *)((char *)(intptr_t)o + 8), name);
}
int32_t jc_dynalink_named_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0 || !dl_is_class(other, "jdk/dynalink/NamedOperation")) return 0;
  int64_t b1 = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t b2 = *(int64_t *)((char *)(intptr_t)other + 8);
  int64_t n1 = *(int64_t *)((char *)(intptr_t)o + 16);
  int64_t n2 = *(int64_t *)((char *)(intptr_t)other + 16);
  if (!dl_equals(b1, b2)) return 0;
  if (n1 == n2) return 1;
  if (n1 == 0 || n2 == 0) return 0;
  return dl_equals(n1, n2);
}
int32_t jc_dynalink_named_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t base = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t name = *(int64_t *)((char *)(intptr_t)o + 16);
  int32_t h = 31 + jc_obj_hashCode(base);
  h = 31 * h + (name ? jc_obj_hashCode(name) : 0);
  return h;
}
int64_t jc_dynalink_named_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t base = jc_dynalink_named_getBaseOperation(o);
  int64_t name = jc_dynalink_named_getName(o);
  int64_t bs = dl_to_string(base);
  int64_t ns = dl_to_string(name);
  char *b = dl_utf8(bs);
  char *n = dl_utf8(ns);
  size_t cap = strlen(b) + strlen(n) + 4;
  char *out = (char *)GC_MALLOC(cap);
  snprintf(out, cap, "%s:%s", b, n);
  return dl_str(out);
}
int64_t jc_dynalink_named_static_getBaseOperation(int64_t op) {
  if (dl_is_class(op, "jdk/dynalink/NamedOperation"))
    return *(int64_t *)((char *)(intptr_t)op + 8);
  return op;
}
int64_t jc_dynalink_named_static_getName(int64_t op) {
  if (dl_is_class(op, "jdk/dynalink/NamedOperation"))
    return *(int64_t *)((char *)(intptr_t)op + 16);
  return 0;
}

static int64_t dl_ns_append_array(int64_t baseArr, int64_t extraArr) {
  int32_t a = dl_alen(baseArr), b = dl_alen(extraArr);
  int64_t out = dl_array("[Ljdk/dynalink/Namespace;", a + b);
  for (int32_t i = 0; i < a; i++) dl_aset(out, i, dl_aget(baseArr, i));
  for (int32_t i = 0; i < b; i++) dl_aset(out, a + i, dl_aget(extraArr, i));
  return out;
}

void jc_dynalink_nsop_init(int64_t o, int64_t base, int64_t namespaces) {
  if (o == 0) jc_throw_null();
  if (base == 0) dl_throw("java/lang/NullPointerException", "baseOperation");
  if (namespaces == 0 || dl_alen(namespaces) == 0)
    dl_throw("java/lang/IllegalArgumentException", "namespaces must not be empty");
  int64_t arr = namespaces;
  int64_t realBase = base;
  if (dl_is_class(base, "jdk/dynalink/NamespaceOperation")) {
    int64_t oldBase = *(int64_t *)((char *)(intptr_t)base + 8);
    int64_t oldNs = *(int64_t *)((char *)(intptr_t)base + 16);
    arr = dl_ns_append_array(oldNs, namespaces);
    realBase = oldBase;
  } else {
    int32_t n = dl_alen(namespaces);
    int64_t copy = dl_array("[Ljdk/dynalink/Namespace;", n);
    for (int32_t i = 0; i < n; i++) dl_aset(copy, i, dl_aget(namespaces, i));
    arr = copy;
  }
  *(int64_t *)((char *)(intptr_t)o + 8) = realBase;
  *(int64_t *)((char *)(intptr_t)o + 16) = arr;
}

int64_t jc_dynalink_nsop_getBaseOperation(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_dynalink_nsop_getNamespaces(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t arr = *(int64_t *)((char *)(intptr_t)o + 16);
  int32_t n = dl_alen(arr);
  int64_t out = dl_array("[Ljdk/dynalink/Namespace;", n);
  for (int32_t i = 0; i < n; i++) dl_aset(out, i, dl_aget(arr, i));
  return out;
}
int32_t jc_dynalink_nsop_getNamespaceCount(int64_t o) {
  if (o == 0) jc_throw_null();
  return dl_alen(*(int64_t *)((char *)(intptr_t)o + 16));
}
int64_t jc_dynalink_nsop_getNamespace(int64_t o, int32_t idx) {
  if (o == 0) jc_throw_null();
  int64_t arr = *(int64_t *)((char *)(intptr_t)o + 16);
  if (idx < 0 || idx >= dl_alen(arr))
    dl_throw("java/lang/IndexOutOfBoundsException", "namespace index");
  return dl_aget(arr, idx);
}
int32_t jc_dynalink_nsop_contains(int64_t o, int64_t ns) {
  if (o == 0) jc_throw_null();
  int64_t arr = *(int64_t *)((char *)(intptr_t)o + 16);
  for (int32_t i = 0; i < dl_alen(arr); i++) if (dl_aget(arr, i) == ns) return 1;
  return 0;
}
int32_t jc_dynalink_nsop_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0 || !dl_is_class(other, "jdk/dynalink/NamespaceOperation")) return 0;
  if (!dl_equals(*(int64_t *)((char *)(intptr_t)o + 8), *(int64_t *)((char *)(intptr_t)other + 8))) return 0;
  int64_t a = *(int64_t *)((char *)(intptr_t)o + 16);
  int64_t b = *(int64_t *)((char *)(intptr_t)other + 16);
  int32_t n = dl_alen(a);
  if (n != dl_alen(b)) return 0;
  for (int32_t i = 0; i < n; i++) if (dl_aget(a, i) != dl_aget(b, i)) return 0;
  return 1;
}
int32_t jc_dynalink_nsop_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  int32_t h = 31 + jc_obj_hashCode(*(int64_t *)((char *)(intptr_t)o + 8));
  int64_t arr = *(int64_t *)((char *)(intptr_t)o + 16);
  for (int32_t i = 0; i < dl_alen(arr); i++) h = 31 * h + jc_obj_hashCode(dl_aget(arr, i));
  return h;
}
int64_t jc_dynalink_nsop_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t base = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t arr = *(int64_t *)((char *)(intptr_t)o + 16);
  int64_t bs = dl_to_string(base);
  char *b = dl_utf8(bs);
  size_t cap = strlen(b) + 2 + (size_t)dl_alen(arr) * 32;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  n += (size_t)snprintf(out + n, cap - n, "%s:", b);
  for (int32_t i = 0; i < dl_alen(arr); i++) {
    if (i > 0) out[n++] = '|';
    int64_t s = dl_to_string(dl_aget(arr, i));
    char *t = dl_utf8(s);
    size_t l = strlen(t);
    if (n + l + 2 > cap) { cap = (n + l + 16) * 2; char *nb = (char *)GC_MALLOC(cap); memcpy(nb, out, n); out = nb; }
    memcpy(out + n, t, l);
    n += l;
  }
  out[n] = 0;
  return jc_string_from_utf8(out, (int32_t)n);
}
int64_t jc_dynalink_nsop_static_getBaseOperation(int64_t op) {
  if (dl_is_class(op, "jdk/dynalink/NamespaceOperation"))
    return *(int64_t *)((char *)(intptr_t)op + 8);
  return op;
}
int64_t jc_dynalink_nsop_static_getNamespaces(int64_t op) {
  if (dl_is_class(op, "jdk/dynalink/NamespaceOperation"))
    return *(int64_t *)((char *)(intptr_t)op + 16);
  return dl_array("[Ljdk/dynalink/Namespace;", 0);
}
int32_t jc_dynalink_nsop_static_contains(int64_t op, int64_t baseOp, int64_t ns) {
  (void)baseOp;
  if (!dl_is_class(op, "jdk/dynalink/NamespaceOperation")) return 0;
  return jc_dynalink_nsop_contains(op, ns);
}
int64_t jc_dynalink_stdns_findFirst(int64_t op) {
  if (dl_is_class(op, "jdk/dynalink/NamedOperation")) op = *(int64_t *)((char *)(intptr_t)op + 8);
  if (!dl_is_class(op, "jdk/dynalink/NamespaceOperation")) return 0;
  int64_t arr = *(int64_t *)((char *)(intptr_t)op + 16);
  for (int32_t i = 0; i < dl_alen(arr); i++) {
    int64_t ns = dl_aget(arr, i);
    if (dl_is_class(ns, "jdk/dynalink/StandardNamespace")) return ns;
  }
  return 0;
}

/* -------------------------------------------------- secure lookup / descriptor */

void jc_dynalink_sls_init(int64_t o, int64_t lookup) {
  if (o == 0) jc_throw_null();
  if (lookup == 0) dl_throw("java/lang/NullPointerException", "lookup");
  *(int64_t *)((char *)(intptr_t)o + 8) = lookup;
}
int64_t jc_dynalink_sls_getLookup(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

void jc_dynalink_csd_init(int64_t o, int64_t lookup, int64_t op, int64_t mt) {
  if (o == 0) jc_throw_null();
  if (lookup == 0 || op == 0 || mt == 0) dl_throw("java/lang/NullPointerException", "argument");
  jc_dynalink_sls_init(o, lookup);
  *(int64_t *)((char *)(intptr_t)o + 16) = op;
  *(int64_t *)((char *)(intptr_t)o + 24) = mt;
}
int64_t jc_dynalink_csd_getOperation(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
int64_t jc_dynalink_csd_getMethodType(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 24);
}
int64_t jc_dynalink_csd_changeMethodType(int64_t o, int64_t mt) {
  if (o == 0 || mt == 0) jc_throw_null();
  int64_t out = dl_obj("jdk/dynalink/CallSiteDescriptor");
  jc_dynalink_csd_init(out, *(int64_t *)((char *)(intptr_t)o + 8),
                       *(int64_t *)((char *)(intptr_t)o + 16), mt);
  return out;
}
int64_t jc_dynalink_csd_changeOperation(int64_t o, int64_t op) {
  if (o == 0 || op == 0) jc_throw_null();
  int64_t out = dl_obj("jdk/dynalink/CallSiteDescriptor");
  jc_dynalink_csd_init(out, *(int64_t *)((char *)(intptr_t)o + 8), op,
                       *(int64_t *)((char *)(intptr_t)o + 24));
  return out;
}
static int32_t dl_lookup_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (jc_mh_lookup_class(a) != jc_mh_lookup_class(b)) return 0;
  if (jc_mh_lookup_prev_class(a) != jc_mh_lookup_prev_class(b)) return 0;
  return jc_mh_lookup_modes(a) == jc_mh_lookup_modes(b);
}
int32_t jc_dynalink_csd_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0 || !dl_is_class(other, "jdk/dynalink/CallSiteDescriptor")) return 0;
  int64_t l1 = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t l2 = *(int64_t *)((char *)(intptr_t)other + 8);
  if (!dl_lookup_eq(l1, l2)) return 0;
  if (!dl_equals(*(int64_t *)((char *)(intptr_t)o + 16), *(int64_t *)((char *)(intptr_t)other + 16))) return 0;
  return jc_mt_equals(*(int64_t *)((char *)(intptr_t)o + 24), *(int64_t *)((char *)(intptr_t)other + 24));
}
int32_t jc_dynalink_csd_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  int32_t h = 31 + (int32_t)((uintptr_t)jc_mh_lookup_class(*(int64_t *)((char *)(intptr_t)o + 8)) & 0xffffffffu);
  h = 31 * h + jc_obj_hashCode(*(int64_t *)((char *)(intptr_t)o + 16));
  h = 31 * h + (int32_t)jc_mt_hashCode(*(int64_t *)((char *)(intptr_t)o + 24));
  return h;
}
int64_t jc_dynalink_csd_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t op = *(int64_t *)((char *)(intptr_t)o + 16);
  int64_t mt = *(int64_t *)((char *)(intptr_t)o + 24);
  int64_t lookup = *(int64_t *)((char *)(intptr_t)o + 8);
  char *opstr = dl_utf8(dl_to_string(op));
  char *mtstr = dl_utf8(jc_mt_toString(mt));
  jc_class *lk = (jc_class *)(intptr_t)jc_mh_lookup_class(lookup);
  const char *clsname = lk && lk->name ? lk->name : "";
  const char *base = strrchr(clsname, '/');
  base = base ? base + 1 : clsname;
  char *out = (char *)GC_MALLOC(strlen(opstr) + strlen(mtstr) + strlen(base) + 4);
  snprintf(out, strlen(opstr) + strlen(mtstr) + strlen(base) + 4, "%s%s@%s", opstr, mtstr, base);
  return dl_str(out);
}

/* --------------------------------------------------------------- linker */

typedef struct DlLazy DlLazy;
typedef struct DlLinker DlLinker;

typedef struct DlFactory {
  int64_t classLoader;
  int64_t prioritized; /* ArrayList */
  int64_t fallback;    /* ArrayList */
  int64_t prelink;
  int64_t conversion;
  int64_t filter;
  int32_t syncOnRelink;
  int32_t unstableThreshold;
  int32_t hasFallback;
} DlFactory;

typedef struct DlLinker {
  int64_t prioritized;
  int64_t fallback;
  int64_t prelink;
  int64_t conversion;
  int64_t filter;
  int32_t syncOnRelink;
  int32_t unstableThreshold;
  int64_t services;
  DlFactory *owner;
} DlLinker;

typedef struct DlLazy {
  DlLinker *linker;
  int64_t site;
  int64_t descriptor;
  char *desc;
  int64_t fallbackHandle;
  int32_t linked;
} DlLazy;

typedef struct DlGuarded {
  int64_t invocation;
  int64_t guard;
  int64_t switchPoints;
  int64_t exception;
} DlGuarded;

typedef struct DlRequest {
  int64_t descriptor;
  int64_t arguments;
  int32_t unstable;
} DlRequest;

static DlFactory *dl_factory_of(int64_t o) {
  if (o == 0) jc_throw_null();
  DlFactory *f = *(DlFactory **)((char *)(intptr_t)o + 8);
  if (f == NULL) {
    f = (DlFactory *)GC_MALLOC(sizeof(DlFactory));
    memset(f, 0, sizeof *f);
    f->prioritized = dl_list_new();
    f->fallback = dl_list_new();
    f->unstableThreshold = 8;
    *(DlFactory **)((char *)(intptr_t)o + 8) = f;
  }
  return f;
}

static DlLinker *dl_linker_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(DlLinker **)((char *)(intptr_t)o + 8);
}

void jc_dynalink_factory_init(int64_t o) {
  if (o == 0) jc_throw_null();
  DlFactory *f = dl_factory_of(o);
  memset(f, 0, sizeof *f);
  f->prioritized = dl_list_new();
  f->fallback = dl_list_new();
  f->unstableThreshold = 8;
}

void jc_dynalink_factory_setClassLoader(int64_t o, int64_t loader) { dl_factory_of(o)->classLoader = loader; }

static void dl_factory_set_list(DlFactory *f, int64_t *dst, int64_t list) {
  if (list == 0) list = dl_list_new();
  *dst = dl_arraylist_from_iterable(list);
}
void jc_dynalink_factory_setPrioritizedList(int64_t o, int64_t list) {
  DlFactory *f = dl_factory_of(o);
  dl_factory_set_list(f, &f->prioritized, list);
}
void jc_dynalink_factory_setPrioritizedArray(int64_t o, int64_t arr) {
  DlFactory *f = dl_factory_of(o);
  int64_t l = dl_list_new();
  if (arr != 0) for (int32_t i = 0; i < dl_alen(arr); i++) jc_list_add(l, dl_aget(arr, i));
  f->prioritized = l;
}
void jc_dynalink_factory_setPrioritizedOne(int64_t o, int64_t linker) {
  DlFactory *f = dl_factory_of(o);
  int64_t l = dl_list_new();
  if (linker != 0) jc_list_add(l, linker);
  f->prioritized = l;
}
void jc_dynalink_factory_setFallbackList(int64_t o, int64_t list) {
  DlFactory *f = dl_factory_of(o);
  dl_factory_set_list(f, &f->fallback, list);
  f->hasFallback = 1;
}
void jc_dynalink_factory_setFallbackArray(int64_t o, int64_t arr) {
  DlFactory *f = dl_factory_of(o);
  int64_t l = dl_list_new();
  if (arr != 0) for (int32_t i = 0; i < dl_alen(arr); i++) jc_list_add(l, dl_aget(arr, i));
  f->fallback = l;
  f->hasFallback = 1;
}
void jc_dynalink_factory_setSync(int64_t o, int32_t v) { dl_factory_of(o)->syncOnRelink = v != 0; }
void jc_dynalink_factory_setThreshold(int64_t o, int32_t v) { dl_factory_of(o)->unstableThreshold = v; }
void jc_dynalink_factory_setPrelink(int64_t o, int64_t v) { dl_factory_of(o)->prelink = v; }
void jc_dynalink_factory_setConv(int64_t o, int64_t v) { dl_factory_of(o)->conversion = v; }
void jc_dynalink_factory_setFilter(int64_t o, int64_t v) { dl_factory_of(o)->filter = v; }

int64_t jc_dynalink_factory_getErrors(int64_t o) {
  (void)o;
  return dl_list_new();
}

int64_t jc_dynalink_factory_create(int64_t o) {
  DlFactory *f = dl_factory_of(o);
  DlLinker *lk = (DlLinker *)GC_MALLOC(sizeof(DlLinker));
  memset(lk, 0, sizeof *lk);
  lk->prioritized = f->prioritized;
  lk->fallback = f->fallback;
  lk->prelink = f->prelink;
  lk->conversion = f->conversion;
  lk->filter = f->filter;
  lk->syncOnRelink = f->syncOnRelink;
  lk->unstableThreshold = f->unstableThreshold;
  lk->owner = f;
  if (!f->hasFallback || jc_list_size(lk->fallback) == 0) {
    int64_t beans = dl_obj("jdk/dynalink/beans/BeansLinker");
    jc_dynalink_beans_init(beans);
    int64_t l = dl_list_new();
    jc_list_add(l, beans);
    lk->fallback = l;
  }
  int64_t linker = dl_obj("jdk/dynalink/DynamicLinker");
  *(DlLinker **)((char *)(intptr_t)linker + 8) = lk;
  return linker;
}

int64_t jc_dynalink_getLinkerServices(int64_t o) {
  DlLinker *lk = dl_linker_of(o);
  if (lk->services == 0) {
    int64_t svc = dl_obj("jc/DynalinkLinkerServices");
    *(DlLinker **)((char *)(intptr_t)svc + 8) = lk;
    lk->services = svc;
  }
  return lk->services;
}

int64_t jc_dynalink_getLinkedCallSiteLocation(void) { return 0; }
int64_t jc_dynalink_null(void) { return 0; }
int32_t jc_dynalink_false(int64_t o) { (void)o; return 0; }
int64_t jc_dynalink_empty_set(int64_t o) { (void)o; return dl_set_new(); }
void jc_dynalink_noop(int64_t o) { (void)o; }
void jc_dynalink_throwable_init(int64_t o, int64_t msg) { jc_throwable_init(o, msg); }

/* --------------------------------------------------------- GuardedInvocation */

static DlGuarded *dl_guarded_of(int64_t o) {
  if (o == 0) jc_throw_null();
  DlGuarded *g = *(DlGuarded **)((char *)(intptr_t)o + 8);
  if (g == NULL) {
    g = (DlGuarded *)GC_MALLOC(sizeof(DlGuarded));
    memset(g, 0, sizeof *g);
    *(DlGuarded **)((char *)(intptr_t)o + 8) = g;
  }
  return g;
}

static int64_t dl_gi_new(int64_t invocation, int64_t guard, int64_t sps, int64_t exc) {
  int64_t o = dl_obj("jdk/dynalink/linker/GuardedInvocation");
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = invocation;
  g->guard = guard;
  g->switchPoints = sps;
  g->exception = exc;
  return o;
}

void jc_dynalink_gi_init1(int64_t o, int64_t inv) {
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = inv; g->guard = 0; g->switchPoints = 0; g->exception = 0;
}
void jc_dynalink_gi_init2(int64_t o, int64_t inv, int64_t guard) {
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = inv; g->guard = guard; g->switchPoints = 0; g->exception = 0;
}
static int64_t dl_sp_array1(int64_t sp) {
  int64_t arr = dl_array("[Ljava/lang/invoke/SwitchPoint;", 1);
  dl_aset(arr, 0, sp);
  return arr;
}
void jc_dynalink_gi_init_sp(int64_t o, int64_t inv, int64_t sp) {
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = inv; g->guard = 0; g->switchPoints = sp ? dl_sp_array1(sp) : 0; g->exception = 0;
}
void jc_dynalink_gi_init2sp(int64_t o, int64_t inv, int64_t guard, int64_t sp) {
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = inv; g->guard = guard; g->switchPoints = sp ? dl_sp_array1(sp) : 0; g->exception = 0;
}
void jc_dynalink_gi_init2spx(int64_t o, int64_t inv, int64_t guard, int64_t sp, int64_t exc) {
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = inv; g->guard = guard; g->switchPoints = sp ? dl_sp_array1(sp) : 0; g->exception = exc;
}
void jc_dynalink_gi_init_full(int64_t o, int64_t inv, int64_t guard, int64_t sps, int64_t exc) {
  DlGuarded *g = dl_guarded_of(o);
  g->invocation = inv; g->guard = guard; g->switchPoints = sps; g->exception = exc;
}
int64_t jc_dynalink_gi_getInvocation(int64_t o) { return dl_guarded_of(o)->invocation; }
int64_t jc_dynalink_gi_getGuard(int64_t o) { return dl_guarded_of(o)->guard; }
int64_t jc_dynalink_gi_getSwitchPoints(int64_t o) {
  int64_t sps = dl_guarded_of(o)->switchPoints;
  if (sps != 0) return sps;
  return dl_array("[Ljava/lang/invoke/SwitchPoint;", 0);
}
int64_t jc_dynalink_gi_getException(int64_t o) { return dl_guarded_of(o)->exception; }
int32_t jc_dynalink_gi_hasBeenInvalidated(int64_t o) {
  DlGuarded *g = dl_guarded_of(o);
  int64_t sps = g->switchPoints;
  for (int32_t i = 0; i < dl_alen(sps); i++) {
    int64_t sp = dl_aget(sps, i);
    if (sp != 0 && jc_dynalink_sp_invalidated(sp)) return 1;
  }
  return 0;
}
int64_t jc_dynalink_gi_replaceMethods(int64_t o, int64_t inv, int64_t guard) {
  DlGuarded *g = dl_guarded_of(o);
  return dl_gi_new(inv, guard, g->switchPoints, g->exception);
}
int64_t jc_dynalink_gi_addSwitchPoint(int64_t o, int64_t sp) {
  DlGuarded *g = dl_guarded_of(o);
  int64_t old = g->switchPoints;
  int32_t n = dl_alen(old);
  int64_t arr = dl_array("[Ljava/lang/invoke/SwitchPoint;", n + 1);
  for (int32_t i = 0; i < n; i++) dl_aset(arr, i, dl_aget(old, i));
  dl_aset(arr, n, sp);
  return dl_gi_new(g->invocation, g->guard, arr, g->exception);
}
int64_t jc_dynalink_gi_asType(int64_t o, int64_t mt) {
  DlGuarded *g = dl_guarded_of(o);
  int64_t inv = g->invocation ? jc_mh_as_type(g->invocation, mt) : 0;
  return dl_gi_new(inv, g->guard, g->switchPoints, g->exception);
}
int64_t jc_dynalink_gi_asType_ls(int64_t o, int64_t ls, int64_t mt) {
  (void)ls;
  return jc_dynalink_gi_asType(o, mt);
}
int64_t jc_dynalink_gi_asType_desc(int64_t o, int64_t desc) {
  return jc_dynalink_gi_asType(o, jc_dynalink_csd_getMethodType(desc));
}
int64_t jc_dynalink_gi_filterArguments(int64_t o, int32_t pos, int64_t filters) {
  DlGuarded *g = dl_guarded_of(o);
  int64_t inv = g->invocation ? jc_mh_feather_arguments(g->invocation, pos, filters) : 0;
  return dl_gi_new(inv, g->guard, g->switchPoints, g->exception);
}
static int64_t dl_class_array_from_list(int64_t list) {
  int32_t n = list ? jc_list_size(list) : 0;
  int64_t arr = dl_array("[Ljava/lang/Class;", n);
  for (int32_t i = 0; i < n; i++) dl_aset(arr, i, jc_list_get(list, i));
  return arr;
}
int64_t jc_dynalink_gi_dropArguments_list(int64_t o, int32_t pos, int64_t list) {
  DlGuarded *g = dl_guarded_of(o);
  int64_t types = dl_class_array_from_list(list);
  int64_t inv = g->invocation ? jc_mh_drop_arguments(g->invocation, pos, types) : 0;
  return dl_gi_new(inv, g->guard, g->switchPoints, g->exception);
}
int64_t jc_dynalink_gi_dropArguments_arr(int64_t o, int32_t pos, int64_t arr) {
  DlGuarded *g = dl_guarded_of(o);
  int64_t inv = g->invocation ? jc_mh_drop_arguments(g->invocation, pos, arr) : 0;
  return dl_gi_new(inv, g->guard, g->switchPoints, g->exception);
}
int64_t jc_dynalink_gi_compose1(int64_t o, int64_t target) {
  DlGuarded *g = dl_guarded_of(o);
  if (g->invocation == 0) return target;
  int64_t inv = jc_mh_filter_return_value(g->invocation, target);
  return inv;
}
int64_t jc_dynalink_gi_compose3(int64_t o, int64_t a1, int64_t a2, int64_t a3) {
  int64_t h = jc_dynalink_gi_compose1(o, a1);
  if (a2 != 0) h = jc_dynalink_gi_compose1(o, a2);
  if (a3 != 0) h = jc_dynalink_gi_compose1(o, a3);
  return h;
}

/* --------------------------------------------------------------- requests */

static DlRequest *dl_request_of(int64_t o) {
  if (o == 0) jc_throw_null();
  if (dl_is_class(o, "jdk/dynalink/linker/support/SimpleLinkRequest")) {
    DlRequest *r = (DlRequest *)GC_MALLOC(sizeof(DlRequest));
    memset(r, 0, sizeof *r);
    r->descriptor = *(int64_t *)((char *)(intptr_t)o + 8);
    r->arguments = *(int64_t *)((char *)(intptr_t)o + 16);
    return r;
  }
  DlRequest *r = *(DlRequest **)((char *)(intptr_t)o + 8);
  if (r == NULL) {
    r = (DlRequest *)GC_MALLOC(sizeof(DlRequest));
    memset(r, 0, sizeof *r);
    *(DlRequest **)((char *)(intptr_t)o + 8) = r;
  }
  return r;
}

void jc_dynalink_slr_init(int64_t o, int64_t desc, int32_t unstable, int64_t args) {
  if (o == 0) jc_throw_null();
  if (desc == 0) dl_throw("java/lang/NullPointerException", "callSiteDescriptor");
  *(int64_t *)((char *)(intptr_t)o + 8) = desc;
  *(int64_t *)((char *)(intptr_t)o + 16) = args;
  if (unstable) {
    DlRequest *r = dl_request_of(o);
    r->unstable = 1;
  }
}
int64_t jc_dynalink_req_getCallSiteDescriptor(int64_t o) { return dl_request_of(o)->descriptor; }
int64_t jc_dynalink_req_getArguments(int64_t o) { return dl_request_of(o)->arguments; }
int64_t jc_dynalink_req_getReceiver(int64_t o) {
  int64_t args = dl_request_of(o)->arguments;
  if (dl_alen(args) == 0) return 0;
  return dl_aget(args, 0);
}
int32_t jc_dynalink_req_isCallSiteUnstable(int64_t o) { return dl_request_of(o)->unstable; }
int64_t jc_dynalink_req_replaceArguments(int64_t o, int64_t desc, int64_t args) {
  DlRequest *old = dl_request_of(o);
  if (dl_is_class(o, "jdk/dynalink/linker/support/SimpleLinkRequest")) {
    int64_t n = dl_obj("jdk/dynalink/linker/support/SimpleLinkRequest");
    jc_dynalink_slr_init(n, desc, old->unstable, args);
    return n;
  }
  int64_t n = dl_obj("jc/DynalinkLinkRequest");
  DlRequest *r = (DlRequest *)GC_MALLOC(sizeof(DlRequest));
  memset(r, 0, sizeof *r);
  r->descriptor = desc; r->arguments = args; r->unstable = old->unstable;
  *(DlRequest **)((char *)(intptr_t)n + 8) = r;
  return n;
}

/* ------------------------------------------------------ linker services */

int64_t jc_dynalink_ls_asType(int64_t o, int64_t mh, int64_t mt) {
  (void)o;
  if (mh == 0 || mt == 0) jc_throw_null();
  return jc_mh_as_type(mh, mt);
}
int64_t jc_dynalink_ls_getTypeConverter(int64_t o, int64_t from, int64_t to) {
  (void)o;
  if (from == 0 || to == 0) jc_throw_null();
  if (from == to) return jc_mh_identity(from);
  if (jc_class_isAssignableFrom((jc_class *)(intptr_t)to, (jc_class *)(intptr_t)from))
    return jc_mh_identity(from);
  return 0;
}
static int32_t dl_is_primitive_class(jc_class *k) {
  if (k == NULL || k->name == NULL) return 0;
  const char *n = k->name;
  return strcmp(n, "boolean") == 0 || strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 ||
         strcmp(n, "short") == 0 || strcmp(n, "int") == 0 || strcmp(n, "long") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0 || strcmp(n, "void") == 0;
}
static int32_t dl_prim_rank(jc_class *k) {
  if (k == NULL || k->name == NULL) return -1;
  const char *n = k->name;
  if (strcmp(n, "boolean") == 0) return 0;
  if (strcmp(n, "byte") == 0) return 1;
  if (strcmp(n, "short") == 0) return 2;
  if (strcmp(n, "char") == 0) return 2;
  if (strcmp(n, "int") == 0) return 3;
  if (strcmp(n, "long") == 0) return 4;
  if (strcmp(n, "float") == 0) return 5;
  if (strcmp(n, "double") == 0) return 6;
  return -1;
}
static int32_t dl_convertible(jc_class *from, jc_class *to) {
  if (from == to) return 1;
  if (from == NULL || to == NULL) return 0;
  if (from->name != NULL && to->name != NULL && strcmp(from->name, to->name) == 0) return 1;
  if (dl_is_primitive_class(from) && dl_is_primitive_class(to)) {
    int a = dl_prim_rank(from), b = dl_prim_rank(to);
    if (strcmp(from->name, "boolean") == 0 || strcmp(to->name, "boolean") == 0)
      return a == b;
    if (from->name[0] == 'c' && to->name[0] != 'c') {
      if (strcmp(to->name, "int") == 0 || strcmp(to->name, "long") == 0 ||
          strcmp(to->name, "float") == 0 || strcmp(to->name, "double") == 0) return 1;
      return 0;
    }
    return a >= 0 && b >= 0 && a <= b;
  }
  return jc_class_isAssignableFrom(to, from);
}
int32_t jc_dynalink_ls_canConvert(int64_t o, int64_t from, int64_t to) {
  (void)o;
  if (from == 0 || to == 0) return 0;
  return dl_convertible((jc_class *)(intptr_t)from, (jc_class *)(intptr_t)to);
}
int64_t jc_dynalink_ls_compareConversion(int64_t o, int64_t from, int64_t to1, int64_t to2) {
  (void)o; (void)from; (void)to1; (void)to2;
  return jc_dynalink_cmp_of(0);
}
int64_t jc_dynalink_ls_filterInternalObjects(int64_t o, int64_t mh) {
  (void)o;
  return mh;
}
int64_t jc_dynalink_ls_getWithLookup(int64_t o, int64_t supplier, int64_t sls) {
  (void)o; (void)sls;
  if (supplier == 0) jc_throw_null();
  return dl_call(supplier, "get", "()Ljava/lang/Object;", 0, NULL);
}

/* Resolve a guarded invocation by trying prioritized then fallback linkers. */
static int64_t dl_services_for(DlLinker *lk) {
  int64_t linker = 0;
  /* Find or create the services object is done on DynamicLinker; create a
   * fresh one if the linker was reached directly. */
  int64_t svc = dl_obj("jc/DynalinkLinkerServices");
  *(DlLinker **)((char *)(intptr_t)svc + 8) = lk;
  (void)linker;
  return svc;
}

static int64_t dl_try_linkers(int64_t list, int64_t request, int64_t services) {
  if (list == 0) return 0;
  int32_t n = jc_list_size(list);
  for (int32_t i = 0; i < n; i++) {
    int64_t linker = jc_list_get(list, i);
    if (linker == 0) continue;
    int64_t g = 0;
    if (dl_is_class(linker, "jdk/dynalink/beans/BeansLinker")) {
      g = jc_dynalink_beans_getGuarded(linker, request, services);
    } else if (dl_is_class(linker, "jdk/dynalink/linker/support/CompositeGuardingDynamicLinker") ||
               dl_is_class(linker, "jdk/dynalink/linker/support/CompositeTypeBasedGuardingDynamicLinker")) {
      g = jc_dynalink_composite_getGuarded(linker, request, services);
    } else {
      g = dl_call2(linker, "getGuardedInvocation",
                   "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;",
                   request, services);
    }
    if (g != 0) return g;
  }
  return 0;
}

static int64_t dl_resolve_guarded(DlLinker *lk, int64_t request, int64_t linkerObj) {
  int64_t services = lk->services;
  if (services == 0) services = dl_services_for(lk);
  if (services == 0) services = dl_obj("jc/DynalinkLinkerServices");
  int64_t g = dl_try_linkers(lk->prioritized, request, services);
  if (g == 0) g = dl_try_linkers(lk->fallback, request, services);
  if (g != 0 && lk->prelink != 0) {
    int64_t f = dl_call3(lk->prelink, "filter",
                         "(Ljdk/dynalink/linker/GuardedInvocation;Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;",
                         g, request, services);
    if (f != 0) g = f;
  }
  (void)linkerObj;
  if (g == 0) dl_throw("jdk/dynalink/NoSuchDynamicMethodException", "no dynamic method");
  return g;
}

int64_t jc_dynalink_ls_getGuardedInvocation(int64_t o, int64_t request) {
  DlLinker *lk = dl_linker_of(o);
  return dl_resolve_guarded(lk, request, 0);
}

/* ------------------------------------------------------------ call sites */

typedef struct DlSiteEntry {
  int64_t site;
  int64_t descriptor;
  struct DlSiteEntry *next;
} DlSiteEntry;

static DlSiteEntry *g_sites;

static void dl_site_record(int64_t site, int64_t descriptor) {
  for (DlSiteEntry *e = g_sites; e != NULL; e = e->next) {
    if (e->site == site) { e->descriptor = descriptor; return; }
  }
  DlSiteEntry *e = (DlSiteEntry *)GC_MALLOC(sizeof(DlSiteEntry));
  e->site = site; e->descriptor = descriptor; e->next = g_sites;
  g_sites = e;
}

static int64_t dl_site_lookup_desc(int64_t site) {
  for (DlSiteEntry *e = g_sites; e != NULL; e = e->next)
    if (e->site == site) return e->descriptor;
  return 0;
}

static int32_t dl_is_runtime_site(int64_t site) {
  if (site == 0) return 0;
  jc_class *k = jc_class_of(site);
  if (k == NULL || k->name == NULL) return 0;
  return strncmp(k->name, "jdk/dynalink/support/", 21) == 0;
}

void jc_dynalink_site_init(int64_t o, int64_t descriptor) {
  if (o == 0 || descriptor == 0) jc_throw_null();
  int64_t mt = jc_dynalink_csd_getMethodType(descriptor);
  jc_callsite_init_mutable_type(o, mt);
  dl_site_record(o, descriptor);
}

int64_t jc_dynalink_site_getDescriptor(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t d = dl_site_lookup_desc(o);
  if (d == 0) {
    jc_class *k = jc_class_of(o);
    if (k != NULL) {
      int64_t m = jc_reflect_method_member(k, "getDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;");
      if (m != 0) {
        int64_t out = dl_invoke_member(m, o, 0, NULL);
        if (out != 0) { dl_site_record(o, out); return out; }
      }
    }
  }
  return d;
}

void jc_dynalink_site_initialize(int64_t o, int64_t mh) {
  if (o == 0) jc_throw_null();
  if (mh == 0) jc_throw_null();
  jc_callsite_set_target(o, mh);
}

void jc_dynalink_site_relink(int64_t o, int64_t guarded, int64_t fallback) {
  if (o == 0) jc_throw_null();
  int64_t inv = 0, guard = 0;
  if (guarded != 0) {
    if (dl_is_class(guarded, "jdk/dynalink/linker/GuardedInvocation")) {
      DlGuarded *g = dl_guarded_of(guarded);
      inv = g->invocation; guard = g->guard;
    } else {
      inv = dl_call(guarded, "getInvocation", "()Ljava/lang/invoke/MethodHandle;", 0, NULL);
      guard = dl_call(guarded, "getGuard", "()Ljava/lang/invoke/MethodHandle;", 0, NULL);
    }
  }
  if (inv == 0) {
    if (fallback == 0) dl_throw("java/lang/NullPointerException", "invocation");
    inv = fallback;
  }
  int64_t siteType = jc_callsite_type(o);
  inv = jc_mh_as_type(inv, siteType);
  int64_t target = inv;
  if (guard != 0 && fallback != 0) {
    int64_t fb = jc_mh_as_type(fallback, siteType);
    target = jc_mh_guard_with_test(guard, inv, fb);
  }
  jc_callsite_set_target(o, target);
}

int32_t jc_dynalink_site_maxChain(int64_t o) { (void)o; return 8; }

/* ------------------------------------------------------- SwitchPoint */

int64_t jc_dynalink_sp_init(int64_t o) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + 8) = 0;
  return 0;
}
int32_t jc_dynalink_sp_invalidated(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + 8) != 0;
}
int64_t jc_dynalink_sp_guard(int64_t o, int64_t test, int64_t target) {
  (void)o;
  if (test == 0 || target == 0) jc_throw_null();
  return target;
}
void jc_dynalink_sp_invalidateAll(int64_t arr) {
  for (int32_t i = 0; i < dl_alen(arr); i++) {
    int64_t sp = dl_aget(arr, i);
    if (sp != 0) *(int32_t *)((char *)(intptr_t)sp + 8) = 1;
  }
}

/* ------------------------------------------------------- Dynalink linking */

static int64_t dl_box_value(jc_class *k, int64_t raw) {
  if (k == NULL || k->name == NULL) return raw;
  const char *n = k->name;
  if (strcmp(n, "int") == 0) return jc_box(jc_class_for_name("java/lang/Integer"), (int64_t)(int32_t)raw);
  if (strcmp(n, "long") == 0) return jc_box(jc_class_for_name("java/lang/Long"), raw);
  if (strcmp(n, "short") == 0) return jc_box(jc_class_for_name("java/lang/Short"), (int64_t)(int16_t)raw);
  if (strcmp(n, "byte") == 0) return jc_box(jc_class_for_name("java/lang/Byte"), (int64_t)(int8_t)raw);
  if (strcmp(n, "char") == 0) return jc_box(jc_class_for_name("java/lang/Character"), (int64_t)(uint16_t)raw);
  if (strcmp(n, "boolean") == 0) return jc_box(jc_class_for_name("java/lang/Boolean"), raw ? 1 : 0);
  if (strcmp(n, "float") == 0) return jc_box(jc_class_for_name("java/lang/Float"), (int64_t)(uint32_t)raw);
  if (strcmp(n, "double") == 0) return jc_box(jc_class_for_name("java/lang/Double"), raw);
  return raw;
}

int64_t jc_dynalink_link(int64_t o, int64_t site) {
  DlLinker *lk = dl_linker_of(o);
  if (site == 0) jc_throw_null();
  int64_t desc = 0;
  if (dl_is_runtime_site(site)) desc = jc_dynalink_site_getDescriptor(site);
  else {
    desc = dl_call(site, "getDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;", 0, NULL);
    if (desc == 0) desc = dl_site_lookup_desc(site);
  }
  if (desc == 0) dl_throw("java/lang/IllegalArgumentException", "call site has no descriptor");
  int64_t mt = jc_dynalink_csd_getMethodType(desc);
  int64_t descStr = jc_mt_to_desc(mt);
  char *ds = dl_utf8(descStr);
  DlLazy *lazy = (DlLazy *)GC_MALLOC(sizeof(DlLazy));
  memset(lazy, 0, sizeof *lazy);
  lazy->linker = lk;
  lazy->site = site;
  lazy->descriptor = desc;
  lazy->desc = ds;
  int64_t h = jc_mh_new_dynalink((int64_t)(intptr_t)lazy, ds);
  lazy->fallbackHandle = h;
  if (dl_is_runtime_site(site)) {
    jc_dynalink_site_initialize(site, h);
  } else {
    dl_call1(site, "initialize", "(Ljava/lang/invoke/MethodHandle;)V", h);
  }
  dl_site_record(site, desc);
  return site;
}

int64_t jc_dynalink_handle_invoke(int64_t state, int64_t *args, int32_t nargs) {
  DlLazy *lazy = (DlLazy *)(intptr_t)state;
  if (lazy == NULL) dl_throw("java/lang/IllegalStateException", "bad dynalink state");
  int64_t desc = lazy->descriptor;
  int64_t mt = jc_dynalink_csd_getMethodType(desc);
  int32_t pc = jc_mt_param_count(mt);
  int64_t objargs = dl_array("[Ljava/lang/Object;", pc);
  for (int32_t i = 0; i < pc && i < nargs; i++) {
    int64_t pk = jc_mt_param_type(mt, i);
    jc_class *pkcls = (jc_class *)(intptr_t)pk;
    int64_t v = args[i];
    if (pkcls != NULL && pkcls->name != NULL && !dl_is_primitive_class(pkcls)) v = args[i];
    else v = dl_box_value(pkcls, args[i]);
    dl_aset(objargs, i, v);
  }
  int64_t req = dl_obj("jc/DynalinkLinkRequest");
  DlRequest *r = (DlRequest *)GC_MALLOC(sizeof(DlRequest));
  memset(r, 0, sizeof *r);
  r->descriptor = desc;
  r->arguments = objargs;
  *(DlRequest **)((char *)(intptr_t)req + 8) = r;

  int64_t guarded = dl_resolve_guarded(lazy->linker, req, 0);
  int64_t inv = 0, guard = 0;
  if (dl_is_class(guarded, "jdk/dynalink/linker/GuardedInvocation")) {
    DlGuarded *g = dl_guarded_of(guarded);
    inv = g->invocation; guard = g->guard;
  } else {
    inv = dl_call(guarded, "getInvocation", "()Ljava/lang/invoke/MethodHandle;", 0, NULL);
    guard = dl_call(guarded, "getGuard", "()Ljava/lang/invoke/MethodHandle;", 0, NULL);
  }
  if (guard != 0) {
    int64_t gmt = jc_mh_type(guard);
    int32_t gpc = jc_mt_param_count(gmt);
    char *gdesc = dl_utf8(jc_mt_to_desc(gmt));
    int64_t gargs[16] = {0};
    for (int32_t i = 0; i < gpc && i < 16 && i < nargs; i++) gargs[i] = args[i];
    int64_t gv = jc_mh_invoke_raw_desc(guard, gdesc, gargs, gpc);
    if (gv == 0) dl_throw("jdk/dynalink/NoSuchDynamicMethodException", "guard failed");
  }
  if (lazy->site != 0 && !lazy->linked) {
    lazy->linked = 1;
    if (dl_is_runtime_site(lazy->site)) {
      jc_dynalink_site_relink(lazy->site, guarded, lazy->fallbackHandle);
    } else {
      dl_call2(lazy->site, "relink",
               "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V",
               guarded, lazy->fallbackHandle);
    }
  }
  if (inv == 0) dl_throw("jdk/dynalink/NoSuchDynamicMethodException", "missing invocation");
  return jc_mh_invoke_raw_desc(inv, lazy->desc, args, nargs);
}

/* ------------------------------------------------------ Beans / StaticClass */

void jc_dynalink_beans_init(int64_t o) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = 0;
}
void jc_dynalink_beans_init_missing(int64_t o, int64_t mmf) {
  jc_dynalink_beans_init(o);
  *(int64_t *)((char *)(intptr_t)o + 8) = mmf;
}
int64_t jc_dynalink_beans_getLinkerForClass(int64_t o, int64_t cls) {
  (void)cls;
  return o;
}
int64_t jc_dynalink_beans_getGuarded(int64_t o, int64_t request, int64_t services) {
  (void)request; (void)services;
  int64_t mmf = o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0;
  if (mmf != 0) {
    int64_t h = dl_call2(mmf, "createMissingMemberHandler",
                         "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljava/lang/invoke/MethodHandle;",
                         request, services);
    if (h != 0) return dl_gi_new(h, 0, 0, 0);
  }
  return 0;
}
int64_t jc_dynalink_linker_getGuarded(int64_t o, int64_t req, int64_t svc) {
  return jc_dynalink_beans_getGuarded(o, req, svc);
}


/* ------------------------------------------------ BeansLinker reflection */

static void dl_set_add_str(int64_t set, const char *s) {
  if (s == NULL || *s == 0) return;
  jc_set_add(set, dl_str(s));
}

static int32_t dl_is_public(int32_t mods) { return (mods & 0x0001) != 0; }
static int32_t dl_is_static(int32_t mods) { return (mods & 0x0008) != 0; }

static char *dl_decapitalize(const char *s) {
  if (s == NULL || *s == 0) return (char *)"";
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, s, n + 1);
  if (n >= 2 && out[0] >= 'A' && out[0] <= 'Z' && out[1] >= 'A' && out[1] <= 'Z')
    return out;
  if (out[0] >= 'A' && out[0] <= 'Z') out[0] = (char)(out[0] - 'A' + 'a');
  return out;
}

static const char *dl_prop_name(const char *method, int32_t *is_set) {
  *is_set = 0;
  if (method == NULL) return NULL;
  if (strncmp(method, "get", 3) == 0 && method[3] != 0) return dl_decapitalize(method + 3);
  if (strncmp(method, "is", 2) == 0 && method[2] != 0) return dl_decapitalize(method + 2);
  if (strncmp(method, "set", 3) == 0 && method[3] != 0) { *is_set = 1; return dl_decapitalize(method + 3); }
  return NULL;
}

static void dl_add_string_methods(int64_t set) {
  static const char *names[] = {"equals", "getClass", "hashCode", "notify", "notifyAll", "toString", "wait"};
  for (int i = 0; i < 7; i++) dl_set_add_str(set, names[i]);
}

static void dl_add_string_props(int64_t set, int32_t kind) {
  static const char *r[] = {"blank", "bytes", "class", "empty"};
  static const char *sr[] = {"CASE_INSENSITIVE_ORDER", "class"};
  static const char *sm[] = {"copyValueOf", "format", "join", "valueOf"};
  static const char *m[] = {
    "charAt", "chars", "codePointAt", "codePointBefore", "codePointCount", "codePoints",
    "compareTo", "compareToIgnoreCase", "concat", "contains", "contentEquals",
    "describeConstable", "endsWith", "equals", "equalsIgnoreCase", "formatted",
    "getBytes", "getChars", "getClass", "hashCode", "indent", "indexOf", "intern",
    "isBlank", "isEmpty", "lastIndexOf", "length", "lines", "matches", "notify",
    "notifyAll", "offsetByCodePoints", "regionMatches", "repeat", "replace",
    "replaceAll", "replaceFirst", "resolveConstantDesc", "split", "splitWithDelimiters",
    "startsWith", "strip", "stripIndent", "stripLeading", "stripTrailing",
    "subSequence", "substring", "toCharArray", "toLowerCase", "toString",
    "toUpperCase", "transform", "translateEscapes", "trim", "wait"
  };
  if (kind == 0) for (int i = 0; i < 4; i++) dl_set_add_str(set, r[i]);
  else if (kind == 2) for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) dl_set_add_str(set, m[i]);
  else if (kind == 3) for (int i = 0; i < 2; i++) dl_set_add_str(set, sr[i]);
  else if (kind == 5) for (int i = 0; i < 4; i++) dl_set_add_str(set, sm[i]);
}

static int64_t dl_beans_props(int64_t cls, int32_t kind) {
  int64_t set = dl_set_new();
  if (cls == 0) return set;
  jc_class *start = (jc_class *)(intptr_t)cls;
  if (start->name != NULL && strcmp(start->name, "java/lang/String") == 0) {
    dl_add_string_props(set, kind);
    return set;
  }
  if (kind == 0 || kind == 3) dl_set_add_str(set, "class");
  if (kind == 2) dl_add_string_methods(set);
  for (jc_class *c = start; c != NULL; c = c->super) {
    if (c->name == NULL) continue;
    if (strcmp(c->name, "java/lang/Object") == 0) {
      if (kind == 2) dl_add_string_methods(set);
      continue;
    }
    int64_t methods = jc_reflect_getDeclaredMethods((int64_t)(intptr_t)c);
    int32_t mn = dl_alen(methods);
    for (int32_t i = 0; i < mn; i++) {
      int64_t m = dl_aget(methods, i);
      if (m == 0) continue;
      int32_t mods = jc_reflect_member_modifiers(m);
      if (!dl_is_public(mods)) continue;
      int32_t stat = dl_is_static(mods);
      int64_t ns = jc_reflect_member_name(m);
      char *name = ns ? dl_utf8(ns) : NULL;
      if (name == NULL) continue;
      if ((kind == 2 && !stat) || (kind == 5 && stat)) {
        dl_set_add_str(set, name);
      }
      int64_t params = jc_reflect_member_params(m);
      int32_t pc = dl_alen(params);
      int64_t rtype = jc_reflect_member_type(m);
      int32_t is_void = rtype != 0 && (jc_class *)(intptr_t)rtype == jc_class_for_name("void");
      int32_t is_set = 0;
      const char *prop = dl_prop_name(name, &is_set);
      if (prop != NULL) {
        if (!stat && !is_set && pc == 0 && !is_void) {
          if (kind == 0) dl_set_add_str(set, prop);
        } else if (!stat && is_set && pc == 1 && is_void) {
          if (kind == 1) dl_set_add_str(set, prop);
        } else if (stat && !is_set && pc == 0 && !is_void) {
          if (kind == 3) dl_set_add_str(set, prop);
        } else if (stat && is_set && pc == 1 && is_void) {
          if (kind == 4) dl_set_add_str(set, prop);
        }
      }
    }
    int64_t fields = jc_reflect_getDeclaredFields((int64_t)(intptr_t)c);
    int32_t fn = dl_alen(fields);
    for (int32_t i = 0; i < fn; i++) {
      int64_t f = dl_aget(fields, i);
      if (f == 0) continue;
      int32_t mods = jc_reflect_member_modifiers(f);
      if (!dl_is_public(mods)) continue;
      int32_t stat = dl_is_static(mods);
      int64_t ns = jc_reflect_member_name(f);
      char *name = ns ? dl_utf8(ns) : NULL;
      if (name == NULL) continue;
      if (!stat && (kind == 0 || kind == 1)) dl_set_add_str(set, name);
      if (stat && (kind == 3 || kind == 4)) dl_set_add_str(set, name);
    }
  }
  return set;
}

int64_t jc_dynalink_beans_props0(int64_t cls) { return dl_beans_props(cls, 0); }
int64_t jc_dynalink_beans_props1(int64_t cls) { return dl_beans_props(cls, 1); }
int64_t jc_dynalink_beans_props2(int64_t cls) { return dl_beans_props(cls, 2); }
int64_t jc_dynalink_beans_props3(int64_t cls) { return dl_beans_props(cls, 3); }
int64_t jc_dynalink_beans_props4(int64_t cls) { return dl_beans_props(cls, 4); }
int64_t jc_dynalink_beans_props5(int64_t cls) { return dl_beans_props(cls, 5); }

int32_t jc_dynalink_isDynamicMethod(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && k->name != NULL && strcmp(k->name, "jdk/dynalink/beans/SimpleDynamicMethod") == 0;
}
int32_t jc_dynalink_isDynamicConstructor(int64_t o) {
  if (!jc_dynalink_isDynamicMethod(o)) return 0;
  return *(int32_t *)((char *)(intptr_t)o + 16) != 0;
}
typedef struct DlSdmEntry {
  int64_t obj;
  int64_t sig;
  struct DlSdmEntry *next;
} DlSdmEntry;
static DlSdmEntry *g_sdm_sigs;

int64_t jc_dynalink_getConstructorMethod(int64_t cls, int64_t sig) {
  if (cls == 0) jc_throw_null();
  int64_t o = dl_obj("jdk/dynalink/beans/SimpleDynamicMethod");
  *(int64_t *)((char *)(intptr_t)o + 8) = cls;
  *(int32_t *)((char *)(intptr_t)o + 16) = 1;
  *(int64_t *)((char *)(intptr_t)o + 24) = sig;
  DlSdmEntry *e = (DlSdmEntry *)GC_MALLOC(sizeof(DlSdmEntry));
  e->obj = o; e->sig = sig; e->next = g_sdm_sigs; g_sdm_sigs = e;
  return o;
}
int64_t jc_dynalink_sdm_toString(int64_t o) {
  if (o == 0) return dl_str("[jdk.dynalink.beans.SimpleDynamicMethod null]");
  jc_class *k = (jc_class *)(intptr_t)(*(int64_t *)((char *)(intptr_t)o + 8));
  const char *cn = k && k->name ? k->name : "?";
  char dotted[512];
  size_t n = 0;
  for (const char *p = cn; *p && n + 1 < sizeof dotted; p++) dotted[n++] = *p == '/' ? '.' : *p;
  dotted[n] = 0;
  int64_t sig = *(int64_t *)((char *)(intptr_t)o + 24);
  char *s = sig ? dl_utf8(sig) : NULL;
  char buf[768];
  snprintf(buf, sizeof buf, "[jdk.dynalink.beans.SimpleDynamicMethod %s(%s)]", dotted, s ? s : "");
  return dl_str(buf);
}

int64_t jc_dynalink_staticclass_forClass(int64_t cls) {
  if (cls == 0) jc_throw_null();
  int64_t o = dl_obj("jdk/dynalink/beans/StaticClass");
  *(int64_t *)((char *)(intptr_t)o + 8) = cls;
  return o;
}
int64_t jc_dynalink_staticclass_getRepresentedClass(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_dynalink_staticclass_toString(int64_t o) {
  int64_t cls = jc_dynalink_staticclass_getRepresentedClass(o);
  jc_class *k = (jc_class *)(intptr_t)cls;
  char buf[512];
  size_t n = 0;
  if (k && k->name) {
    n = (size_t)snprintf(buf, sizeof buf, "static(%s)", k->name);
  } else n = (size_t)snprintf(buf, sizeof buf, "static(?)");
  return dl_str(buf);
}

/* --------------------------------------------------------- internal filter */

void jc_dynalink_filter_init(int64_t o, int64_t pf, int64_t rf) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = pf;
  *(int64_t *)((char *)(intptr_t)o + 16) = rf;
}
int64_t jc_dynalink_filter_transform(int64_t o, int64_t mh) {
  (void)o;
  return mh;
}

/* -------------------------------------------------------- composite linkers */

static int64_t dl_iterable_to_list(int64_t it) {
  if (it == 0) return dl_list_new();
  if (dl_is_class(it, "java/util/ArrayList") || jc_instanceof(it, jc_class_for_name("java/util/List")))
    return it;
  return dl_arraylist_from_iterable(it);
}

void jc_dynalink_composite_init(int64_t o, int64_t it) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = dl_iterable_to_list(it);
}
int32_t jc_dynalink_composite_canLinkType(int64_t o, int64_t cls) {
  if (o == 0) return 0;
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  for (int32_t i = 0; i < jc_list_size(list); i++) {
    int64_t l = jc_list_get(list, i);
    if (l == 0) continue;
    int64_t r = dl_call1(l, "canLinkType", "(Ljava/lang/Class;)Z", cls);
    if (r != 0) return 1;
  }
  return 0;
}
int64_t jc_dynalink_composite_getGuarded(int64_t o, int64_t req, int64_t svc) {
  if (o == 0) return 0;
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  return dl_try_linkers(list, req, svc);
}
int64_t jc_dynalink_composite_optimize(int64_t it) {
  return dl_iterable_to_list(it);
}

/* ----------------------------------------------------------- TypeUtilities */

int32_t jc_dynalink_tu_isSubtype(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = (jc_class *)(intptr_t)a;
  jc_class *kb = (jc_class *)(intptr_t)b;
  if (ka->name && kb->name && strcmp(ka->name, kb->name) == 0) return 1;
  return jc_class_isAssignableFrom(kb, ka);
}
int32_t jc_dynalink_tu_isInvocationConvertible(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return 0;
  return dl_convertible((jc_class *)(intptr_t)a, (jc_class *)(intptr_t)b);
}
int32_t jc_dynalink_tu_isConvertibleWithoutLoss(int64_t a, int64_t b) {
  return jc_dynalink_tu_isInvocationConvertible(a, b);
}
int64_t jc_dynalink_tu_getPrimitiveTypeByName(int64_t s) {
  if (s == 0) return 0;
  char *n = dl_utf8(s);
  const char *names[] = {"boolean", "byte", "char", "short", "int", "long", "float", "double", "void"};
  for (int i = 0; i < 9; i++) if (strcmp(n, names[i]) == 0)
    return (int64_t)(intptr_t)jc_class_for_name(names[i]);
  return 0;
}
int64_t jc_dynalink_tu_getPrimitiveType(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->name == NULL) return 0;
  struct { const char *w; const char *p; } map[] = {
    {"java/lang/Boolean", "boolean"}, {"java/lang/Byte", "byte"},
    {"java/lang/Character", "char"}, {"java/lang/Short", "short"},
    {"java/lang/Integer", "int"}, {"java/lang/Long", "long"},
    {"java/lang/Float", "float"}, {"java/lang/Double", "double"},
    {"java/lang/Void", "void"},
  };
  for (int i = 0; i < 9; i++) if (strcmp(k->name, map[i].w) == 0)
    return (int64_t)(intptr_t)jc_class_for_name(map[i].p);
  return 0;
}
int64_t jc_dynalink_tu_getWrapperType(int64_t cls) {
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->name == NULL) return 0;
  struct { const char *p; const char *w; } map[] = {
    {"boolean", "java/lang/Boolean"}, {"byte", "java/lang/Byte"},
    {"char", "java/lang/Character"}, {"short", "java/lang/Short"},
    {"int", "java/lang/Integer"}, {"long", "java/lang/Long"},
    {"float", "java/lang/Float"}, {"double", "java/lang/Double"},
    {"void", "java/lang/Void"},
  };
  for (int i = 0; i < 9; i++) if (strcmp(k->name, map[i].p) == 0)
    return (int64_t)(intptr_t)jc_class_for_name(map[i].w);
  return 0;
}
int32_t jc_dynalink_tu_isWrapperType(int64_t cls) {
  return jc_dynalink_tu_getPrimitiveType(cls) != 0;
}
