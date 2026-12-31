/* JMX MBeanServer, platform MXBeans, remote connector and management agent. */
#include "jc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <time.h>
#ifndef JC_NO_GC
#include <gc.h>
#endif
#ifdef _WIN32
#include <process.h>
#define MGMT_GETPID() _getpid()
#else
#include <unistd.h>
#define MGMT_GETPID() getpid()
#endif

static int64_t mgmt_str(const char *s) { if (!s) s = ""; return jc_string_from_utf8(s, (int32_t)strlen(s)); }
static char *mgmt_utf8(int64_t s) {
  if (!s) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}
static char *mgmt_dup(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s);
  char *o = (char *)GC_MALLOC(n + 1);
  memcpy(o, s, n + 1);
  return o;
}
static int64_t mgmt_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}
static int64_t mgmt_array(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("[Ljava/lang/Object;");
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}
static int32_t mgmt_alen(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t mgmt_aget(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  return *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size);
}
static void mgmt_aset(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  if (arr->elem_size == 8) *(int64_t *)(arr->data + (size_t)i * 8) = v;
  else if (arr->elem_size == 4) *(int32_t *)(arr->data + (size_t)i * 4) = (int32_t)v;
  else if (arr->elem_size == 2) *(uint16_t *)(arr->data + (size_t)i * 2) = (uint16_t)v;
  else *(uint8_t *)(arr->data + (size_t)i) = (uint8_t)v;
}
static void mgmt_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}
static void mgmt_throw_attr_not_found(const char *a) {
  char msg[512]; snprintf(msg, sizeof msg, "No such attribute: %s", a ? a : "null");
  mgmt_throw("javax/management/AttributeNotFoundException", msg);
}
static void mgmt_throw_no_operation(const char *op) {
  char msg[512]; snprintf(msg, sizeof msg, "No such operation: %s", op ? op : "null");
  mgmt_throw("javax/management/ReflectionException", msg);
}
static void mgmt_throw_instance_not_found(int64_t name) {
  char *ns = name ? mgmt_utf8(jc_jmx_objname_toString(name)) : NULL;
  mgmt_throw("javax/management/InstanceNotFoundException", ns ? ns : "null");
}
static int64_t mgmt_box_int(int32_t v) { return jc_box(jc_class_for_name("java/lang/Integer"), v); }
static int64_t mgmt_box_long(int64_t v) { return jc_box(jc_class_for_name("java/lang/Long"), v); }
static int64_t mgmt_box_bool(int32_t v) { return jc_box(jc_class_for_name("java/lang/Boolean"), v ? 1 : 0); }
static int64_t mgmt_box_double(int64_t bits) { return jc_box(jc_class_for_name("java/lang/Double"), bits); }
static int64_t mgmt_double_bits(double d) { int64_t b; memcpy(&b, &d, sizeof b); return b; }
static int64_t mgmt_list_new(void) { int64_t o = mgmt_obj("java/util/ArrayList"); if (o) jc_list_init(o); return o; }
static int64_t mgmt_set_new(void) { int64_t o = mgmt_obj("java/util/HashSet"); if (o) jc_hashset_init(o); return o; }
static int64_t mgmt_map_new(void) { int64_t o = mgmt_obj("java/util/HashMap"); if (o) jc_map_init(o); return o; }
static void *mgmt_state(int64_t o) { return o ? *(void **)((char *)(intptr_t)o + 8) : NULL; }
static void mgmt_set_state(int64_t o, void *st) { if (o) *(void **)((char *)(intptr_t)o + 8) = st; }
static void *mgmt_salloc(int64_t o, size_t n) { void *st = GC_MALLOC(n); memset(st, 0, n); mgmt_set_state(o, st); return st; }
static int64_t mgmt_class_str(int64_t obj) {
  if (!obj) return mgmt_str("");
  jc_class *k = jc_class_of(obj);
  if (!k || !k->name) return mgmt_str("java.lang.Object");
  char buf[512]; size_t n = strlen(k->name); if (n >= sizeof buf) n = sizeof buf - 1;
  for (size_t i = 0; i < n; i++) buf[i] = k->name[i] == '/' ? '.' : k->name[i];
  buf[n] = 0;
  return mgmt_str(buf);
}
static const char *mgmt_class_c(int64_t o) { if (!o) return ""; jc_class *k = jc_class_of(o); return k && k->name ? k->name : ""; }
typedef struct { int32_t kind, index; int64_t object_name; void *nbs; } mgmt_bean_state;
enum { MGMT_RUNTIME = 0, MGMT_MEMORY = 1, MGMT_THREAD = 2, MGMT_CLASSLOADING = 3, MGMT_OS = 4, MGMT_COMPILATION = 5, MGMT_POOL = 10, MGMT_MANAGER = 11, MGMT_GC = 12, MGMT_BUFFER = 13, MGMT_DELEGATE = 14, MGMT_HOTSPOT = 15, MGMT_JFR = 16 };
#if defined(__GNUC__) || defined(__clang__)
int64_t jc_jfr_mxbean(void) __attribute__((weak, visibility("hidden")));
#else
int64_t jc_jfr_mxbean(void);
#endif
static int64_t mgmt_jfr_mxbean(void) { return jc_jfr_mxbean ? jc_jfr_mxbean() : 0; }
static int32_t is_platform_bean(int64_t s) {
  const char *cn = mgmt_class_c(s);
  return cn && strstr(cn, "MXBean") &&
         (!strncmp(cn, "java/lang/management/", 21) || !strncmp(cn, "com/sun/management/", 19));
}
void jc_mgmt_memusage_init(int64_t s, int64_t init, int64_t used, int64_t comm, int64_t max);
int64_t jc_mgmt_gcinfo_before(int64_t s);
int64_t jc_mgmt_gcinfo_after(int64_t s);
int64_t jc_mgmt_gcinfo_get(int64_t s, int64_t key);
int64_t jc_mgmt_gcinfo_values(int64_t s);
int64_t jc_mgmt_gcinfo_compositeType(int64_t s);
int64_t jc_mgmt_gcinfo_toString(int64_t s);
int64_t jc_mgmt_gcinfo_getAll(int64_t s, int64_t keys);
int32_t jc_mgmt_gcinfo_containsValue(int64_t s, int64_t v);
int32_t jc_mgmt_gcinfo_equals(int64_t a, int64_t b);
int32_t jc_mgmt_gcinfo_hashCode(int64_t s);
int64_t jc_mgmt_lock_from(int64_t cd);
int64_t jc_mgmt_monitor_from(int64_t cd);
int64_t jc_mgmt_lock_toString(int64_t s);
int64_t jc_mgmt_pool_collectionUsage(int64_t s);
int64_t jc_mgmt_cd_compositeType(int64_t s);
static int64_t om_simple_type(int32_t i);
static int64_t om_usage_type(void);
static int64_t om_mni_type(void);
static void jc_mgmt_check_usage_notifications(void);

/* Open MBean composite data types */
typedef struct {
  int32_t kind, simple;
  int64_t type_name, desc, class_name;
  int32_t n;
  int64_t *keys, *key_descs, *types;
} mgmt_opentype;
typedef struct { int64_t type; int32_t n; int64_t *keys, *vals; } mgmt_cd;
static int64_t g_simple_types[14];
static const char *om_simple_names[14] = {
  "java.lang.Void", "java.lang.Boolean", "java.lang.Character", "java.lang.Byte",
  "java.lang.Short", "java.lang.Integer", "java.lang.Long", "java.lang.Float",
  "java.lang.Double", "java.lang.String", "java.math.BigDecimal", "java.math.BigInteger",
  "java.util.Date", "javax.management.ObjectName"
};
static mgmt_opentype *om_type(int64_t o) { return o ? (mgmt_opentype *)mgmt_state(o) : NULL; }
static mgmt_cd *om_cd(int64_t o) { return o ? (mgmt_cd *)mgmt_state(o) : NULL; }
static int64_t om_simple_type(int32_t i) {
  if (i < 0 || i >= 14) return 0;
  if (g_simple_types[i]) return g_simple_types[i];
  int64_t o = mgmt_obj("javax/management/openmbean/SimpleType");
  if (!o) return 0;
  mgmt_opentype *t = (mgmt_opentype *)mgmt_salloc(o, sizeof(mgmt_opentype));
  t->kind = 0; t->simple = i;
  t->type_name = mgmt_str(om_simple_names[i]);
  t->desc = mgmt_str(om_simple_names[i]);
  t->class_name = mgmt_str(om_simple_names[i]);
  g_simple_types[i] = o;
  return o;
}
static int32_t om_key_index(mgmt_opentype *t, int64_t key) {
  if (!t || t->kind != 1 || !key) return -1;
  for (int32_t i = 0; i < t->n; i++) if (jc_str_equals(t->keys[i], key)) return i;
  return -1;
}
static int32_t om_str_empty(int64_t s) {
  if (!s) return 1;
  return jc_str_length(jc_str_trim(s)) == 0;
}
static int32_t om_type_matches(mgmt_opentype *want, mgmt_opentype *have) {
  if (!want || !have || want->kind != have->kind) return 0;
  if (want->kind == 0) return want->simple == have->simple;
  for (int32_t i = 0; i < want->n; i++) {
    int32_t j = om_key_index(have, want->keys[i]);
    if (j < 0) return 0;
    if (!om_type_matches(om_type(want->types[i]), om_type(have->types[j]))) return 0;
  }
  return 1;
}
static int32_t om_type_assignable(mgmt_opentype *base, mgmt_opentype *other) {
  if (!base || !other || base->kind != other->kind) return 0;
  if (base->kind == 0) return base->simple == other->simple;
  if (!jc_str_equals(base->type_name, other->type_name)) return 0;
  for (int32_t i = 0; i < base->n; i++) {
    int32_t j = om_key_index(other, base->keys[i]);
    if (j < 0) return 0;
    if (!om_type_assignable(om_type(base->types[i]), om_type(other->types[j]))) return 0;
  }
  return 1;
}
static int32_t om_cd_matches_ct(int64_t cd, int64_t expected_ct) {
  if (!cd) return 0;
  int64_t actual_ct = jc_mgmt_cd_compositeType(cd);
  mgmt_opentype *want = om_type(expected_ct), *have = om_type(actual_ct);
  if (!want || !have || want->kind != 1 || have->kind != 1) return 0;
  return om_type_matches(want, have);
}
void jc_mgmt_compositetype_init(int64_t s, int64_t type_name, int64_t desc, int64_t names, int64_t descs, int64_t types) {
  if (!s) jc_throw_null();
  if (om_str_empty(type_name)) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument typeName cannot be null or empty");
    return;
  }
  if (om_str_empty(desc)) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument description cannot be null or empty");
    return;
  }
  if (!names || mgmt_alen(names) == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument itemNames[] cannot be null or empty.");
    return;
  }
  if (!descs || mgmt_alen(descs) == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument itemDescriptions[] cannot be null or empty.");
    return;
  }
  if (!types || mgmt_alen(types) == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument itemTypes[] cannot be null or empty.");
    return;
  }
  int32_t nn = mgmt_alen(names), nd = mgmt_alen(descs), nt = mgmt_alen(types);
  for (int32_t i = 0; i < nn; i++) if (!mgmt_aget(names, i)) {
    char msg[128]; snprintf(msg, sizeof msg, "Argument's element itemNames[%d] cannot be null.", i);
    mgmt_throw("java/lang/IllegalArgumentException", msg); return;
  }
  for (int32_t i = 0; i < nd; i++) if (!mgmt_aget(descs, i)) {
    char msg[128]; snprintf(msg, sizeof msg, "Argument's element itemDescriptions[%d] cannot be null.", i);
    mgmt_throw("java/lang/IllegalArgumentException", msg); return;
  }
  for (int32_t i = 0; i < nt; i++) if (!mgmt_aget(types, i)) {
    char msg[128]; snprintf(msg, sizeof msg, "Argument's element itemTypes[%d] cannot be null.", i);
    mgmt_throw("java/lang/IllegalArgumentException", msg); return;
  }
  for (int32_t i = 0; i < nn; i++) if (om_str_empty(mgmt_aget(names, i))) {
    char msg[128]; snprintf(msg, sizeof msg, "Argument's element itemNames[%d] cannot be an empty string.", i);
    mgmt_throw("java/lang/IllegalArgumentException", msg); return;
  }
  for (int32_t i = 0; i < nd; i++) if (om_str_empty(mgmt_aget(descs, i))) {
    char msg[128]; snprintf(msg, sizeof msg, "Argument's element itemDescriptions[%d] cannot be an empty string.", i);
    mgmt_throw("java/lang/IllegalArgumentException", msg); return;
  }
  if (nn != nd || nn != nt) {
    char msg[256];
    snprintf(msg, sizeof msg, "Array arguments itemNames[], itemDescriptions[] and itemTypes[] should be of same length (got %d, %d and %d).", nn, nd, nt);
    mgmt_throw("java/lang/IllegalArgumentException", msg); return;
  }
  int32_t n = nn;
  mgmt_opentype *t = (mgmt_opentype *)mgmt_salloc(s, sizeof(mgmt_opentype));
  t->kind = 1; t->simple = -1; t->type_name = jc_str_trim(type_name); t->desc = jc_str_trim(desc);
  t->class_name = mgmt_str("javax.management.openmbean.CompositeData"); t->n = n;
  t->keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  t->key_descs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  t->types = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) {
    t->keys[i] = jc_str_trim(mgmt_aget(names, i));
    t->key_descs[i] = jc_str_trim(mgmt_aget(descs, i));
    t->types[i] = mgmt_aget(types, i);
    for (int32_t j = 0; j < i; j++) if (jc_str_equals(t->keys[j], t->keys[i])) {
      char msg[160];
      snprintf(msg, sizeof msg, "Argument's element itemNames[%d]=\"%s\" duplicates a previous item names.", i, mgmt_utf8(mgmt_aget(names, i)));
      mgmt_throw("javax/management/openmbean/OpenDataException", msg); return;
    }
  }
  for (int32_t i = 1; i < n; i++) {
    int64_t k = t->keys[i], d = t->key_descs[i], ty = t->types[i];
    int32_t j = i - 1;
    while (j >= 0 && jc_str_compareTo(t->keys[j], k) > 0) {
      t->keys[j + 1] = t->keys[j]; t->key_descs[j + 1] = t->key_descs[j]; t->types[j + 1] = t->types[j]; j--;
    }
    t->keys[j + 1] = k; t->key_descs[j + 1] = d; t->types[j + 1] = ty;
  }
}
int32_t jc_mgmt_compositetype_containsKey(int64_t s, int64_t key) {
  if (!key) return 0;
  return om_key_index(om_type(s), key) >= 0;
}
int64_t jc_mgmt_compositetype_itemDesc(int64_t s, int64_t key) {
  mgmt_opentype *t = om_type(s); int32_t i = om_key_index(t, key);
  if (i < 0) return 0;
  return t->key_descs[i];
}
int64_t jc_mgmt_compositetype_itemType(int64_t s, int64_t key) {
  mgmt_opentype *t = om_type(s); int32_t i = om_key_index(t, key);
  if (i < 0) return 0;
  return t->types[i];
}
int64_t jc_mgmt_compositetype_keySet(int64_t s) {
  mgmt_opentype *t = om_type(s);
  int64_t set = mgmt_obj("java/util/TreeSet");
  if (set) jc_treeset_init(set);
  if (t && t->kind == 1) for (int32_t i = 0; i < t->n; i++) jc_treeset_add(set, t->keys[i]);
  return jc_collections_unmodifiable_set(set);
}
int64_t jc_mgmt_opentype_className(int64_t s) { mgmt_opentype *t = om_type(s); return t ? t->class_name : mgmt_str(""); }
int64_t jc_mgmt_opentype_typeName(int64_t s) { mgmt_opentype *t = om_type(s); return t ? t->type_name : mgmt_str(""); }
int64_t jc_mgmt_opentype_desc(int64_t s) { mgmt_opentype *t = om_type(s); return t ? t->desc : mgmt_str(""); }
int32_t jc_mgmt_opentype_isArray(int64_t s) { (void)s; return 0; }
int32_t jc_mgmt_opentype_isValue(int64_t s, int64_t v) {
  mgmt_opentype *t = om_type(s); if (!t) return 0;
  if (!v) return 0;
  if (t->kind == 0) {
    const char *vn = mgmt_class_c(v);
    switch (t->simple) {
      case 0: return !strcmp(vn, "java/lang/Void");
      case 1: return !strcmp(vn, "java/lang/Boolean");
      case 2: return !strcmp(vn, "java/lang/Character");
      case 3: return !strcmp(vn, "java/lang/Byte");
      case 4: return !strcmp(vn, "java/lang/Short");
      case 5: return !strcmp(vn, "java/lang/Integer");
      case 6: return !strcmp(vn, "java/lang/Long");
      case 7: return !strcmp(vn, "java/lang/Float");
      case 8: return !strcmp(vn, "java/lang/Double");
      case 9: return !strcmp(vn, "java/lang/String");
      case 10: return !strcmp(vn, "java/math/BigDecimal");
      case 11: return !strcmp(vn, "java/math/BigInteger");
      case 12: return !strcmp(vn, "java/util/Date");
      case 13: return !strcmp(vn, "javax/management/ObjectName");
    }
    return 0;
  }
  int64_t actual_ct = jc_mgmt_cd_compositeType(v);
  return om_type_assignable(t, om_type(actual_ct));
}
int32_t jc_mgmt_opentype_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  mgmt_opentype *x = om_type(a), *y = om_type(b); if (!x || !y) return 0;
  if (x->kind != y->kind || !jc_str_equals(x->type_name, y->type_name)) return 0;
  if (x->kind == 0) return x->simple == y->simple;
  if (x->n != y->n) return 0;
  for (int32_t i = 0; i < x->n; i++) {
    if (!jc_str_equals(x->keys[i], y->keys[i])) return 0;
    if (!jc_mgmt_opentype_equals(x->types[i], y->types[i])) return 0;
  }
  return 1;
}
int32_t jc_mgmt_opentype_hashCode(int64_t s) {
  mgmt_opentype *t = om_type(s); if (!t) return 0;
  uint32_t h;
  if (t->kind == 0) h = (uint32_t)jc_str_hashCode(t->class_name);
  else {
    h = (uint32_t)jc_str_hashCode(t->type_name);
    for (int32_t i = 0; i < t->n; i++) {
      h += (uint32_t)jc_str_hashCode(t->keys[i]);
      h += (uint32_t)jc_mgmt_opentype_hashCode(t->types[i]);
    }
  }
  return (int32_t)h;
}
static int64_t om_opentype_string(int64_t s);
int64_t jc_mgmt_opentype_toString(int64_t s) {
  mgmt_opentype *t = om_type(s); if (!t) return mgmt_str("");
  if (t->kind == 0) {
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, mgmt_str("javax.management.openmbean.SimpleType(name="));
    jc_sb_append_str(sb, t->type_name); jc_sb_append_char(sb, ')');
    return jc_sb_to_string(sb);
  }
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, mgmt_str("javax.management.openmbean.CompositeType(name="));
  jc_sb_append_str(sb, t->type_name); jc_sb_append_str(sb, mgmt_str(",items=("));
  for (int32_t i = 0; i < t->n; i++) {
    if (i) jc_sb_append_char(sb, ',');
    jc_sb_append_str(sb, mgmt_str("(itemName=")); jc_sb_append_str(sb, t->keys[i]);
    jc_sb_append_str(sb, mgmt_str(",itemType="));
    jc_sb_append_str(sb, om_opentype_string(t->types[i])); jc_sb_append_char(sb, ')');
  }
  jc_sb_append_str(sb, mgmt_str("))"));
  return jc_sb_to_string(sb);
}
static int64_t om_opentype_string(int64_t s) { return jc_mgmt_opentype_toString(s); }
static int32_t om_cd_find(mgmt_cd *d, int64_t key) {
  if (!d || !key) return -1;
  for (int32_t i = 0; i < d->n; i++) if (jc_str_equals(d->keys[i], key)) return i;
  return -1;
}
void jc_mgmt_cdsupport_init_arrays(int64_t s, int64_t ct, int64_t names, int64_t vals) {
  if (!s) jc_throw_null();
  if (!names || !vals) {
    mgmt_throw("java/lang/IllegalArgumentException", "Null itemNames or itemValues");
    return;
  }
  int32_t nn = mgmt_alen(names), nv = mgmt_alen(vals);
  if (nn == 0 || nv == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Empty itemNames or itemValues");
    return;
  }
  if (nn != nv) {
    char msg[128];
    snprintf(msg, sizeof msg, "Different lengths: itemNames[%d], itemValues[%d]", nn, nv);
    mgmt_throw("java/lang/IllegalArgumentException", msg);
    return;
  }
  int32_t n = nn;
  int64_t *ks = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  int64_t *vs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t i = 0; i < n; i++) {
    int64_t k = mgmt_aget(names, i);
    if (!k || jc_str_length(k) == 0) {
      mgmt_throw("java/lang/IllegalArgumentException", "Null or empty item name");
      return;
    }
    for (int32_t j = 0; j < i; j++) if (jc_str_equals(ks[j], k)) {
      char msg[256];
      snprintf(msg, sizeof msg, "Duplicate item name %s", mgmt_utf8(k));
      mgmt_throw("javax/management/openmbean/OpenDataException", msg);
      return;
    }
    ks[i] = k;
    vs[i] = mgmt_aget(vals, i);
  }
  for (int32_t i = 1; i < n; i++) {
    int64_t k = ks[i], v = vs[i]; int32_t j = i - 1;
    while (j >= 0 && jc_str_compareTo(ks[j], k) > 0) { ks[j + 1] = ks[j]; vs[j + 1] = vs[j]; j--; }
    ks[j + 1] = k; vs[j + 1] = v;
  }
  if (!ct) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument compositeType cannot be null.");
    return;
  }
  mgmt_opentype *t = om_type(ct);
  if (t && t->kind == 1) {
    int32_t match = (n == t->n);
    for (int32_t i = 0; match && i < t->n; i++) {
      int32_t found = 0;
      for (int32_t j = 0; j < n; j++) if (jc_str_equals(t->keys[i], ks[j])) { found = 1; break; }
      if (!found) match = 0;
    }
    if (!match) {
      int64_t sb = jc_sb_new();
      jc_sb_append_str(sb, mgmt_str("Item names do not match CompositeType: names in items but not in CompositeType: ["));
      int32_t first = 1;
      for (int32_t i = 0; i < n; i++) if (om_key_index(t, ks[i]) < 0) {
        if (!first) jc_sb_append_str(sb, mgmt_str(", "));
        jc_sb_append_str(sb, ks[i]); first = 0;
      }
      jc_sb_append_str(sb, mgmt_str("]; names in CompositeType but not in items: ["));
      first = 1;
      for (int32_t i = 0; i < t->n; i++) {
        int32_t found = 0;
        for (int32_t j = 0; j < n; j++) if (jc_str_equals(t->keys[i], ks[j])) { found = 1; break; }
        if (!found) {
          if (!first) jc_sb_append_str(sb, mgmt_str(", "));
          jc_sb_append_str(sb, t->keys[i]); first = 0;
        }
      }
      jc_sb_append_char(sb, ']');
      mgmt_throw("javax/management/openmbean/OpenDataException", mgmt_utf8(jc_sb_to_string(sb)));
      return;
    }
    for (int32_t i = 0; i < n; i++) {
      int32_t ti = om_key_index(t, ks[i]);
      if (ti >= 0 && vs[i] && !jc_mgmt_opentype_isValue(t->types[ti], vs[i])) {
        char msg[512];
        snprintf(msg, sizeof msg, "Argument value of wrong type for item %s: value %s, type %s",
                 mgmt_utf8(ks[i]), mgmt_utf8(jc_obj_toString(vs[i])),
                 mgmt_utf8(jc_mgmt_opentype_toString(t->types[ti])));
        mgmt_throw("javax/management/openmbean/OpenDataException", msg);
        return;
      }
    }
  }
  mgmt_cd *d = (mgmt_cd *)mgmt_salloc(s, sizeof(mgmt_cd));
  d->type = ct; d->n = n; d->keys = ks; d->vals = vs;
}
void jc_mgmt_cdsupport_init_map(int64_t s, int64_t ct, int64_t map) {
  if (!s) jc_throw_null();
  if (!map) {
    mgmt_throw("java/lang/IllegalArgumentException", "Null or empty items map");
    return;
  }
  jc_map *src = (jc_map *)(intptr_t)map;
  int32_t n = src->size;
  if (n == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Null or empty items map");
    return;
  }
  int64_t names = mgmt_array("[Ljava/lang/String;", n), vals = mgmt_array("[Ljava/lang/Object;", n);
  for (int32_t i = 0; i < n; i++) {
    int64_t k = src->keys[i];
    if (!k) {
      mgmt_throw("java/lang/IllegalArgumentException", "Null or empty item name");
      return;
    }
    if (strcmp(mgmt_class_c(k), "java/lang/String")) {
      char msg[128]; snprintf(msg, sizeof msg, "Item name is not string: %lld", (long long)k);
      mgmt_throw("java/lang/ArrayStoreException", msg);
      return;
    }
    if (jc_str_length(k) == 0) {
      mgmt_throw("java/lang/IllegalArgumentException", "Null or empty item name");
      return;
    }
    mgmt_aset(names, i, k);
    mgmt_aset(vals, i, src->vals[i]);
  }
  jc_mgmt_cdsupport_init_arrays(s, ct, names, vals);
}
int64_t jc_mgmt_cd_compositeType(int64_t s) {
  if (!s) return 0;
  if (!strcmp(mgmt_class_c(s), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_compositeType(s);
  if (!strcmp(mgmt_class_c(s), "javax/management/openmbean/CompositeDataSupport")) {
    mgmt_cd *d = om_cd(s); return d ? d->type : 0;
  }
  jc_class *iface = jc_class_for_name("javax/management/openmbean/CompositeData");
  if (iface) {
    void *fn = jc_itab_lookup_opt(jc_class_of(s), iface, "getCompositeType", "()Ljavax/management/openmbean/CompositeType;");
    if (fn) return ((int64_t (*)(int64_t))fn)(s);
  }
  mgmt_cd *d = om_cd(s); return d ? d->type : 0;
}
static int64_t om_cd_get_key(int64_t s, int64_t key) {
  if (!s) jc_throw_null();
  if (!key) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument key cannot be a null or empty String.");
    return 0;
  }
  int64_t k = jc_str_trim(key);
  if (jc_str_length(k) == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument key cannot be a null or empty String.");
    return 0;
  }
  const char *cn = mgmt_class_c(s);
  if (!strcmp(cn, "javax/management/openmbean/CompositeDataSupport")) {
    mgmt_cd *d = om_cd(s); int32_t i = om_cd_find(d, k);
    if (i < 0) {
      char msg[256];
      snprintf(msg, sizeof msg, "Argument key=\"%s\" is not an existing item name for this CompositeData instance.", mgmt_utf8(k));
      mgmt_throw("javax/management/openmbean/InvalidKeyException", msg);
      return 0;
    }
    return d->vals[i];
  }
  if (!strcmp(cn, "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_get(s, k);
  jc_class *iface = jc_class_for_name("javax/management/openmbean/CompositeData");
  if (iface) {
    void *fn = jc_itab_lookup_opt(jc_class_of(s), iface, "get", "(Ljava/lang/String;)Ljava/lang/Object;");
    if (fn) return ((int64_t (*)(int64_t, int64_t))fn)(s, k);
  }
  return 0;
}
int64_t jc_mgmt_cd_get(int64_t s, int64_t key) { return om_cd_get_key(s, key); }
static int32_t om_cd_contains(int64_t s, int64_t key) {
  if (!s || !key) return 0;
  const char *cn = mgmt_class_c(s);
  if (!strcmp(cn, "javax/management/openmbean/CompositeDataSupport")) return om_cd_find(om_cd(s), key) >= 0;
  if (!strcmp(cn, "com/sun/management/GcInfo")) {
    char *k = mgmt_utf8(key);
    return k && (!strcmp(k, "id") || !strcmp(k, "startTime") || !strcmp(k, "endTime") ||
                 !strcmp(k, "duration") || !strcmp(k, "memoryUsageBeforeGc") || !strcmp(k, "memoryUsageAfterGc"));
  }
  jc_class *iface = jc_class_for_name("javax/management/openmbean/CompositeData");
  if (iface) {
    void *fn = jc_itab_lookup_opt(jc_class_of(s), iface, "containsKey", "(Ljava/lang/String;)Z");
    if (fn) return ((int32_t (*)(int64_t, int64_t))fn)(s, key);
  }
  return 0;
}
static int64_t om_cd_get_required(int64_t s, const char *key) {
  if (!s) { mgmt_throw("java/lang/NullPointerException", "CompositeData"); return 0; }
  int64_t k = mgmt_str(key);
  if (!om_cd_contains(s, k)) {
    char msg[256]; snprintf(msg, sizeof msg, "Invalid composite data: item %s missing", key);
    mgmt_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  const char *cn = mgmt_class_c(s);
  if (!strcmp(cn, "com/sun/management/GcInfo")) {
    if (!strcmp(key, "memoryUsageBeforeGc")) return jc_mgmt_gcinfo_before(s);
    if (!strcmp(key, "memoryUsageAfterGc")) return jc_mgmt_gcinfo_after(s);
  }
  return jc_mgmt_cd_get(s, k);
}
int64_t jc_mgmt_cd_getAll(int64_t s, int64_t keys) {
  if (!s) jc_throw_null();
  if (!keys || mgmt_alen(keys) == 0) return mgmt_array("[Ljava/lang/Object;", 0);
  if (!strcmp(mgmt_class_c(s), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_getAll(s, keys);
  int32_t n = mgmt_alen(keys); int64_t out = mgmt_array("[Ljava/lang/Object;", n);
  for (int32_t i = 0; i < n; i++) mgmt_aset(out, i, jc_mgmt_cd_get(s, mgmt_aget(keys, i)));
  return out;
}
int32_t jc_mgmt_cd_containsKey(int64_t s, int64_t key) { return om_cd_contains(s, key); }
int32_t jc_mgmt_cd_containsValue(int64_t s, int64_t val) {
  if (s && !strcmp(mgmt_class_c(s), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_containsValue(s, val);
  mgmt_cd *d = om_cd(s); if (!d) return 0;
  for (int32_t i = 0; i < d->n; i++) if (jc_obj_equals(d->vals[i], val)) return 1;
  return 0;
}
int64_t jc_mgmt_cd_values(int64_t s) {
  if (s && !strcmp(mgmt_class_c(s), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_values(s);
  mgmt_cd *d = om_cd(s); int64_t l = mgmt_list_new();
  if (d) for (int32_t i = 0; i < d->n; i++) jc_list_add(l, d->vals[i]);
  return jc_collections_unmodifiable_collection(l, 0);
}
int32_t jc_mgmt_cd_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a && b && !strcmp(mgmt_class_c(a), "com/sun/management/GcInfo") && !strcmp(mgmt_class_c(b), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_equals(a, b);
  mgmt_cd *x = om_cd(a), *y = om_cd(b); if (!x || !y || x->n != y->n) return 0;
  if (x->type != y->type && !jc_mgmt_opentype_equals(x->type, y->type)) return 0;
  for (int32_t i = 0; i < x->n; i++) {
    int32_t j = om_cd_find(y, x->keys[i]); if (j < 0) return 0;
    if (x->vals[i] != y->vals[j] && !jc_obj_equals(x->vals[i], y->vals[j])) return 0;
  }
  return 1;
}
int32_t jc_mgmt_cd_hashCode(int64_t s) {
  if (s && !strcmp(mgmt_class_c(s), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_hashCode(s);
  mgmt_cd *d = om_cd(s); if (!d) return 0;
  int32_t h = 0;
  for (int32_t i = 0; i < d->n; i++) h += jc_str_hashCode(d->keys[i]) ^ (int32_t)(intptr_t)d->vals[i];
  return h;
}
int64_t jc_mgmt_cd_toString(int64_t s) {
  if (s && !strcmp(mgmt_class_c(s), "com/sun/management/GcInfo")) return jc_mgmt_gcinfo_toString(s);
  mgmt_cd *d = om_cd(s); int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, mgmt_str("javax.management.openmbean.CompositeDataSupport(compositeType="));
  if (d && d->type) jc_sb_append_str(sb, jc_mgmt_opentype_toString(d->type));
  jc_sb_append_str(sb, mgmt_str(",contents={"));
  if (d) for (int32_t i = 0; i < d->n; i++) {
    if (i) jc_sb_append_str(sb, mgmt_str(", "));
    jc_sb_append_obj(sb, d->keys[i]); jc_sb_append_char(sb, '='); jc_sb_append_obj(sb, d->vals[i]);
  }
  jc_sb_append_str(sb, mgmt_str("})")); return jc_sb_to_string(sb);
}

/* enums and constants */
static int64_t g_memtypes[2], g_thread_states[6], g_const[8];
int64_t jc_mgmt_memory_type(int32_t i) {
  if (i < 0 || i >= 2) return 0;
  if (g_memtypes[i]) return g_memtypes[i];
  const char *n[2] = {"HEAP", "NON_HEAP"};
  int64_t o = mgmt_obj("java/lang/management/MemoryType");
  if (o) { jc_enum_init(o, mgmt_str(n[i]), i); g_memtypes[i] = o; }
  return o;
}
int64_t jc_mgmt_thread_state(int32_t i) {
  if (i < 0 || i >= 6) return 0;
  if (g_thread_states[i]) return g_thread_states[i];
  const char *n[6] = {"NEW", "RUNNABLE", "BLOCKED", "WAITING", "TIMED_WAITING", "TERMINATED"};
  int64_t o = mgmt_obj("java/lang/Thread$State");
  if (o) { jc_enum_init(o, mgmt_str(n[i]), i); g_thread_states[i] = o; }
  return o;
}
int64_t jc_mgmt_memory_type_values(void) {
  int64_t a = mgmt_array("[Ljava/lang/management/MemoryType;", 2);
  mgmt_aset(a, 0, jc_mgmt_memory_type(0)); mgmt_aset(a, 1, jc_mgmt_memory_type(1)); return a;
}
int64_t jc_mgmt_thread_state_values(void) {
  int64_t a = mgmt_array("[Ljava/lang/Thread$State;", 6);
  for (int i = 0; i < 6; i++) mgmt_aset(a, i, jc_mgmt_thread_state(i)); return a;
}
int64_t jc_mgmt_memory_type_valueOf(int64_t s) {
  char *n = mgmt_utf8(s);
  if (n && !strcmp(n, "HEAP")) return jc_mgmt_memory_type(0);
  if (n && !strcmp(n, "NON_HEAP")) return jc_mgmt_memory_type(1);
  mgmt_throw("java/lang/IllegalArgumentException", "No enum constant MemoryType"); return 0;
}
int64_t jc_mgmt_thread_state_valueOf(int64_t s) {
  char *n = mgmt_utf8(s);
  const char *names[6] = {"NEW", "RUNNABLE", "BLOCKED", "WAITING", "TIMED_WAITING", "TERMINATED"};
  for (int i = 0; n && i < 6; i++) if (!strcmp(n, names[i])) return jc_mgmt_thread_state(i);
  mgmt_throw("java/lang/IllegalArgumentException", "No enum constant Thread.State"); return 0;
}
int64_t jc_mgmt_memory_type_toString(int64_t o) { return mgmt_str(jc_enum_ordinal(o) == 1 ? "Non-heap memory" : "Heap memory"); }
static int64_t on_from_text(const char *text, int throwing);
int64_t jc_mgmt_const(int32_t id) {
  if (id == 0) { if (!g_const[0]) g_const[0] = on_from_text("*:*", 0); return g_const[0]; }
  if (id == 1) {
    if (!g_const[1]) { int64_t d = mgmt_obj("javax/management/ImmutableDescriptor"); if (d) { mgmt_salloc(d, sizeof(void *) * 2); *(int32_t *)mgmt_state(d) = 0; g_const[1] = d; } }
    return g_const[1];
  }
  if (id == 2) { if (!g_const[2]) g_const[2] = on_from_text("JMImplementation:type=MBeanServerDelegate", 0); return g_const[2]; }
  if (id == 3) { if (!g_const[3]) g_const[3] = mgmt_str("javax.management.MBeanServerDelegate"); return g_const[3]; }
  switch (id) {
    case 4: return mgmt_str("java.management.memory.threshold.exceeded");
    case 5: return mgmt_str("java.management.memory.collection.threshold.exceeded");
    case 6: return mgmt_str("com.sun.management.gc.notification");
    case 7: return mgmt_str("java.lang:type=ClassLoading");
    case 8: return mgmt_str("java.lang:type=Compilation");
    case 9: return mgmt_str("java.lang:type=Memory");
    case 10: return mgmt_str("java.lang:type=OperatingSystem");
    case 11: return mgmt_str("java.lang:type=Runtime");
    case 12: return mgmt_str("java.lang:type=Threading");
    case 13: return mgmt_str("java.lang:type=GarbageCollector");
    case 14: return mgmt_str("java.lang:type=MemoryManager");
    case 15: return mgmt_str("java.lang:type=MemoryPool");
  }
  if (id >= 20 && id < 34) return om_simple_type(id - 20);
  return 0;
}

/* ObjectName */
typedef struct jmx_kv { char *key, *val, *raw; } jmx_kv;
typedef struct jmx_objname {
  char *domain, *canon, *canon_keys, *list_keys;
  jmx_kv *kv; int32_t nkv, domain_pat, prop_list_pat, prop_val_pat;
} jmx_objname;
static int on_wild(const char *s) { return s && (strchr(s, '*') || strchr(s, '?')); }
static int on_match(const char *p, const char *s) {
  if (!on_wild(p)) return !strcmp(p, s);
  const char *star = NULL, *ss = NULL;
  while (*s) {
    if (*p == '?' || (*p && *p == *s)) { p++; s++; }
    else if (*p == '*') { star = p++; ss = s; }
    else if (star) { p = star + 1; s = ++ss; }
    else return 0;
  }
  while (*p == '*') p++;
  return *p == 0;
}
static void on_app(char **b, size_t *l, size_t *c, char ch) {
  if (*l + 2 > *c) { size_t nc = *c ? *c * 2 : 32; char *nb = (char *)GC_MALLOC(nc); if (*b && *l) memcpy(nb, *b, *l); *b = nb; *c = nc; }
  (*b)[(*l)++] = ch; (*b)[*l] = 0;
}
static void on_apps(char **b, size_t *l, size_t *c, const char *s) { for (; *s; s++) on_app(b, l, c, *s); }
static int on_kvcmp(const void *a, const void *b) { return strcmp(((const jmx_kv *)a)->key, ((const jmx_kv *)b)->key); }
static void on_build(jmx_objname *on) {
  jmx_kv *s = (jmx_kv *)GC_MALLOC(sizeof(jmx_kv) * (size_t)(on->nkv > 0 ? on->nkv : 1));
  for (int32_t i = 0; i < on->nkv; i++) s[i] = on->kv[i];
  if (on->nkv > 1) qsort(s, (size_t)on->nkv, sizeof(jmx_kv), on_kvcmp);
  char *list = NULL, *ck = NULL, *cn = NULL; size_t ll = 0, lc = 0, kl = 0, kc = 0, nl = 0, nc = 0;
  for (int32_t i = 0; i < on->nkv; i++) {
    if (i) { on_app(&list, &ll, &lc, ','); on_app(&ck, &kl, &kc, ','); }
    on_apps(&list, &ll, &lc, on->kv[i].key); on_app(&list, &ll, &lc, '='); on_apps(&list, &ll, &lc, on->kv[i].raw);
    on_apps(&ck, &kl, &kc, s[i].key); on_app(&ck, &kl, &kc, '='); on_apps(&ck, &kl, &kc, s[i].raw);
  }
  if (on->prop_list_pat) {
    if (on->nkv) { on_app(&list, &ll, &lc, ','); on_app(&ck, &kl, &kc, ','); }
    on_app(&list, &ll, &lc, '*'); on_app(&ck, &kl, &kc, '*');
  }
  on_apps(&cn, &nl, &nc, on->domain); on_app(&cn, &nl, &nc, ':'); on_apps(&cn, &nl, &nc, ck ? ck : "");
  on->list_keys = list ? list : mgmt_dup("");
  on->canon_keys = ck ? ck : mgmt_dup("");
  on->canon = cn ? cn : mgmt_dup("");
}
static int on_parse(const char *text, jmx_objname **out, char **err) {
  *out = NULL;
  if (!text) { *err = mgmt_dup("null"); return 0; }
  const char *colon = NULL; int inq = 0, esc = 0;
  for (const char *p = text; *p; p++) {
    if (esc) { esc = 0; continue; }
    if (inq && *p == '\\') { esc = 1; continue; }
    if (*p == '"') { inq = !inq; continue; }
    if (!inq && *p == ':') { colon = p; break; }
  }
  if (!colon) { *err = mgmt_dup("missing ':'"); return 0; }
  jmx_objname *on = (jmx_objname *)GC_MALLOC(sizeof(jmx_objname)); memset(on, 0, sizeof *on);
  size_t dn = (size_t)(colon - text);
  char *dom = (char *)GC_MALLOC(dn + 1); memcpy(dom, text, dn); dom[dn] = 0;
  char *ds = dom; while (*ds == ' ' || *ds == '\t') ds++;
  size_t de = strlen(ds); while (de && (ds[de - 1] == ' ' || ds[de - 1] == '\t')) ds[--de] = 0;
  if (!*ds || strpbrk(ds, ":,=\"") ) { *err = mgmt_dup("invalid domain"); return 0; }
  on->domain = mgmt_dup(ds); on->domain_pat = on_wild(on->domain);
  int cap = 4; on->kv = (jmx_kv *)GC_MALLOC(sizeof(jmx_kv) * (size_t)cap);
  const char *p = colon + 1;
  while (*p) {
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) break;
    if (*p == '*') { const char *q = p + 1; while (*q == ' ' || *q == '\t') q++; if (!*q) { on->prop_list_pat = 1; break; } }
    char *key = NULL, *val = NULL; size_t kl = 0, kc = 0, vl = 0, vc = 0;
    const char *raw_start = NULL; int have_eq = 0; inq = 0; esc = 0;
    while (*p) {
      char c = *p;
      if (esc) { if (have_eq) on_app(&val, &vl, &vc, c); else on_app(&key, &kl, &kc, c); esc = 0; p++; continue; }
      if (inq) {
        if (c == '\\') { esc = 1; p++; continue; }
        if (c == '"') { inq = 0; p++; continue; }
        if (have_eq) on_app(&val, &vl, &vc, c); else on_app(&key, &kl, &kc, c);
        p++; continue;
      }
      if (c == '"') { inq = 1; p++; continue; }
      if (c == '=' && !have_eq) { have_eq = 1; p++; raw_start = p; continue; }
      if (c == ',') break;
      if (have_eq) on_app(&val, &vl, &vc, c); else on_app(&key, &kl, &kc, c);
      p++;
    }
    const char *raw_end = p; while (*p == ',') p++;
    if (!have_eq) { *err = mgmt_dup("bad property"); return 0; }
    char *ks = key ? key : mgmt_dup(""); while (*ks == ' ' || *ks == '\t') ks++;
    size_t ke = strlen(ks); while (ke && (ks[ke - 1] == ' ' || ks[ke - 1] == '\t')) ks[--ke] = 0;
    char *vs = val ? val : mgmt_dup(""); while (*vs == ' ' || *vs == '\t') vs++;
    size_t ve = strlen(vs); while (ve && (vs[ve - 1] == ' ' || vs[ve - 1] == '\t')) vs[--ve] = 0;
    if (!*ks) { *err = mgmt_dup("empty key"); return 0; }
    char *raw = NULL;
    if (raw_start && raw_start <= raw_end) {
      const char *rs = raw_start, *re = raw_end;
      while (rs < re && (*rs == ' ' || *rs == '\t')) rs++;
      while (re > rs && (re[-1] == ' ' || re[-1] == '\t')) re--;
      raw = (char *)GC_MALLOC((size_t)(re - rs) + 1); memcpy(raw, rs, (size_t)(re - rs)); raw[re - rs] = 0;
    }
    if (!raw) raw = mgmt_dup(vs);
    if (on->nkv == cap) { cap *= 2; jmx_kv *nv = (jmx_kv *)GC_MALLOC(sizeof(jmx_kv) * (size_t)cap); memcpy(nv, on->kv, sizeof(jmx_kv) * (size_t)on->nkv); on->kv = nv; }
    for (int32_t i = 0; i < on->nkv; i++) if (!strcmp(on->kv[i].key, ks)) {
      char msg[512]; snprintf(msg, sizeof msg, "key `%s' already defined", ks); *err = mgmt_dup(msg); return 0;
    }
    on->kv[on->nkv].key = mgmt_dup(ks); on->kv[on->nkv].val = mgmt_dup(vs); on->kv[on->nkv].raw = mgmt_dup(raw); on->nkv++;
    if (on_wild(vs)) on->prop_val_pat = 1;
    if (on_wild(ks)) on->prop_list_pat = 1;
  }
  on_build(on); *out = on; return 1;
}
static jmx_objname *on_of(int64_t o) {
  if (!o) jc_throw_null();
  jmx_objname *on = (jmx_objname *)mgmt_state(o);
  if (!on) mgmt_throw("javax/management/RuntimeOperationsException", "uninitialised ObjectName");
  return on;
}
static int64_t on_from_text(const char *text, int throwing) {
  jmx_objname *on = NULL; char *err = NULL;
  if (!on_parse(text, &on, &err)) {
    if (throwing) mgmt_throw("javax/management/MalformedObjectNameException", err ? err : "malformed ObjectName");
    return 0;
  }
  int64_t o = mgmt_obj("javax/management/ObjectName");
  if (o) mgmt_set_state(o, on);
  return o;
}
static int64_t on_from_parts(int64_t dom, int64_t k, int64_t v) {
  if (!k || !v) jc_throw_null();
  int64_t sb = jc_sb_new(); jc_sb_append_str(sb, k); jc_sb_append_char(sb, '='); jc_sb_append_str(sb, v);
  char *d = mgmt_utf8(dom), *ks = mgmt_utf8(jc_sb_to_string(sb));
  if (!d) jc_throw_null();
  size_t n = strlen(d) + strlen(ks) + 3; char *buf = (char *)GC_MALLOC(n); snprintf(buf, n, "%s:%s", d, ks);
  return on_from_text(buf, 1);
}
static int64_t on_from_table(int64_t dom, int64_t table) {
  char *d = mgmt_utf8(dom); if (!d) jc_throw_null();
  int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str(d)); jc_sb_append_char(sb, ':');
  int first = 1;
  if (table && jc_class_of(table) && !strcmp(jc_class_of(table)->name, "java/util/Hashtable")) {
    jc_map *m = (jc_map *)(intptr_t)table;
    for (int32_t i = 0; i < m->size; i++) {
      if (!first) jc_sb_append_char(sb, ',');
      first = 0;
      jc_sb_append_obj(sb, m->keys[i]); jc_sb_append_char(sb, '=');
      char *vv = mgmt_utf8(jc_obj_toString(m->vals[i]));
      int q = vv && strpbrk(vv, ",=:\"*?\\\n\r");
      if (q) { jc_sb_append_char(sb, '"'); for (char *x = vv; *x; x++) { if (*x == '"' || *x == '\\') jc_sb_append_char(sb, '\\'); jc_sb_append_char(sb, *x); } jc_sb_append_char(sb, '"'); }
      else jc_sb_append_str(sb, m->vals[i]);
    }
  }
  return on_from_text(mgmt_utf8(jc_sb_to_string(sb)), 1);
}
void jc_jmx_objname_init_str(int64_t self, int64_t text) { if (!text) jc_throw_null(); int64_t o = on_from_text(mgmt_utf8(text), 1); if (o) mgmt_set_state(self, mgmt_state(o)); }
void jc_jmx_objname_init_parts(int64_t self, int64_t d, int64_t k, int64_t v) { int64_t o = on_from_parts(d, k, v); if (o) mgmt_set_state(self, mgmt_state(o)); }
void jc_jmx_objname_init_table(int64_t self, int64_t d, int64_t t) { int64_t o = on_from_table(d, t); if (o) mgmt_set_state(self, mgmt_state(o)); }
int64_t jc_jmx_objname_get_instance_str(int64_t s) { if (!s) jc_throw_null(); return on_from_text(mgmt_utf8(s), 1); }
int64_t jc_jmx_objname_get_instance_parts(int64_t d, int64_t k, int64_t v) { return on_from_parts(d, k, v); }
int64_t jc_jmx_objname_get_instance_table(int64_t d, int64_t t) { return on_from_table(d, t); }
int64_t jc_jmx_objname_get_instance_on(int64_t o) { if (!o) jc_throw_null(); return o; }
int32_t jc_jmx_objname_isPattern(int64_t o) { jmx_objname *n = on_of(o); return n->domain_pat || n->prop_list_pat || n->prop_val_pat; }
int32_t jc_jmx_objname_isDomainPattern(int64_t o) { return on_of(o)->domain_pat; }
int32_t jc_jmx_objname_isPropertyPattern(int64_t o) { jmx_objname *n = on_of(o); return n->prop_list_pat || n->prop_val_pat; }
int32_t jc_jmx_objname_isPropertyListPattern(int64_t o) { return on_of(o)->prop_list_pat; }
int32_t jc_jmx_objname_isPropertyValuePattern(int64_t o) { return on_of(o)->prop_val_pat; }
int32_t jc_jmx_objname_isPropertyValuePatternFor(int64_t o, int64_t k) {
  jmx_objname *n = on_of(o); char *ks = mgmt_utf8(k); if (!ks) return 0;
  for (int32_t i = 0; i < n->nkv; i++) if (!strcmp(n->kv[i].key, ks)) return on_wild(n->kv[i].val);
  return 0;
}
int64_t jc_jmx_objname_getCanonicalName(int64_t o) { return mgmt_str(on_of(o)->canon); }
int64_t jc_jmx_objname_getDomain(int64_t o) { return mgmt_str(on_of(o)->domain); }
int64_t jc_jmx_objname_getKeyProperty(int64_t o, int64_t k) {
  jmx_objname *n = on_of(o); char *ks = mgmt_utf8(k); if (!ks) return 0;
  for (int32_t i = 0; i < n->nkv; i++) if (!strcmp(n->kv[i].key, ks)) return mgmt_str(n->kv[i].raw);
  return 0;
}
int64_t jc_jmx_objname_getKeyPropertyList(int64_t o) {
  jmx_objname *n = on_of(o); int64_t t = mgmt_obj("java/util/Hashtable"); if (!t) return 0;
  jc_map_init(t);
  for (int32_t i = 0; i < n->nkv; i++) jc_map_put(t, mgmt_str(n->kv[i].key), mgmt_str(n->kv[i].raw));
  return t;
}
int64_t jc_jmx_objname_getKeyPropertyListString(int64_t o) { return mgmt_str(on_of(o)->list_keys); }
int64_t jc_jmx_objname_getCanonicalKeyPropertyListString(int64_t o) { return mgmt_str(on_of(o)->canon_keys); }
int64_t jc_jmx_objname_toString(int64_t o) { return mgmt_str(on_of(o)->canon); }
int32_t jc_jmx_objname_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (!ka || !kb || strcmp(ka->name, "javax/management/ObjectName") || strcmp(kb->name, "javax/management/ObjectName")) return 0;
  jmx_objname *x = (jmx_objname *)mgmt_state(a), *y = (jmx_objname *)mgmt_state(b);
  return x && y && !strcmp(x->canon, y->canon);
}
static int32_t java_hash(const char *s) { int32_t h = 0; for (; *s; s++) h = 31 * h + (unsigned char)*s; return h; }
int32_t jc_jmx_objname_hashCode(int64_t o) { return java_hash(on_of(o)->canon); }
int64_t jc_jmx_objname_quote(int64_t s) {
  if (!s) jc_throw_null();
  char *in = mgmt_utf8(s); size_t n = strlen(in), k = 0;
  char *out = (char *)GC_MALLOC(n * 2 + 3); out[k++] = '"';
  for (size_t i = 0; i < n; i++) {
    char c = in[i];
    if (c == '\n') { out[k++] = '\\'; out[k++] = 'n'; }
    else if (c == '\r') { out[k++] = '\\'; out[k++] = 'r'; }
    else if (c == '\t') { out[k++] = '\\'; out[k++] = 't'; }
    else if (c == '\f') { out[k++] = '\\'; out[k++] = 'f'; }
    else if (c == '"' || c == '\\') { out[k++] = '\\'; out[k++] = c; }
    else out[k++] = c;
  }
  out[k++] = '"'; out[k] = 0; return mgmt_str(out);
}
int64_t jc_jmx_objname_unquote(int64_t s) {
  if (!s) jc_throw_null();
  char *in = mgmt_utf8(s); size_t n = strlen(in), k = 0;
  int q = n >= 2 && in[0] == '"' && in[n - 1] == '"';
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = q ? 1 : 0; i < (q ? n - 1 : n); i++) {
    if (q && in[i] == '\\' && i + 1 < n - 1) {
      i++; char c = in[i];
      if (c == 'n') out[k++] = '\n'; else if (c == 'r') out[k++] = '\r'; else if (c == 't') out[k++] = '\t';
      else if (c == 'f') out[k++] = '\f'; else out[k++] = c;
    } else out[k++] = in[i];
  }
  out[k] = 0; return mgmt_str(out);
}
static const char *on_val(jmx_objname *n, const char *k) {
  for (int32_t i = 0; i < n->nkv; i++) if (!strcmp(n->kv[i].key, k)) return n->kv[i].val;
  return NULL;
}
int32_t jc_jmx_objname_apply(int64_t self, int64_t target) {
  if (!self || !target) return 0;
  jmx_objname *p = on_of(self), *t = on_of(target);
  if (!on_match(p->domain, t->domain)) return 0;
  if (p->prop_list_pat) {
    if (t->nkv < p->nkv) return 0;
    for (int32_t i = 0; i < p->nkv; i++) { const char *v = on_val(t, p->kv[i].key); if (!v || !on_match(p->kv[i].val, v)) return 0; }
    return 1;
  }
  if (p->nkv != t->nkv) return 0;
  for (int32_t i = 0; i < p->nkv; i++) { const char *v = on_val(t, p->kv[i].key); if (!v || !on_match(p->kv[i].val, v)) return 0; }
  return 1;
}
int32_t jc_jmx_objname_compareTo(int64_t a, int64_t b) {
  jmx_objname *x = on_of(a), *y = on_of(b);
  int c = strcmp(x->domain, y->domain); if (c) return c < 0 ? -1 : 1;
  c = strcmp(x->canon_keys, y->canon_keys); return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

/* ObjectInstance, Attribute, AttributeList */
typedef struct { int64_t name, cls; } jmx_oi;
static int64_t oi_new(int64_t name, int64_t cls) {
  int64_t o = mgmt_obj("javax/management/ObjectInstance"); if (!o) return 0;
  jmx_oi *st = (jmx_oi *)mgmt_salloc(o, sizeof(jmx_oi)); st->name = name; st->cls = cls; return o;
}
void jc_jmx_objectinstance_init(int64_t self, int64_t name, int64_t cls) {
  if (!self || !name || !cls) jc_throw_null();
  jmx_oi *st = (jmx_oi *)mgmt_salloc(self, sizeof(jmx_oi)); st->name = name; st->cls = cls;
}
void jc_jmx_objectinstance_init_str(int64_t self, int64_t name, int64_t cls) {
  int64_t on = on_from_text(mgmt_utf8(name), 1); jc_jmx_objectinstance_init(self, on, cls);
}
int64_t jc_jmx_objectinstance_getObjectName(int64_t self) { jmx_oi *st = (jmx_oi *)mgmt_state(self); return st ? st->name : 0; }
int64_t jc_jmx_objectinstance_getClassName(int64_t self) { jmx_oi *st = (jmx_oi *)mgmt_state(self); return st ? st->cls : 0; }
int32_t jc_jmx_objectinstance_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (!ka || !kb || strcmp(ka->name, "javax/management/ObjectInstance") || strcmp(kb->name, "javax/management/ObjectInstance")) return 0;
  jmx_oi *x = (jmx_oi *)mgmt_state(a), *y = (jmx_oi *)mgmt_state(b);
  return x && y && jc_jmx_objname_equals(x->name, y->name) && jc_str_equals(x->cls, y->cls);
}
int32_t jc_jmx_objectinstance_hashCode(int64_t self) {
  jmx_oi *x = (jmx_oi *)mgmt_state(self); return x ? jc_jmx_objname_hashCode(x->name) ^ jc_str_hashCode(x->cls) : 0;
}
int64_t jc_jmx_objectinstance_toString(int64_t self) {
  jmx_oi *st = (jmx_oi *)mgmt_state(self); int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, mgmt_str("ObjectInstance[objectName="));
  if (st) { jc_sb_append_str(sb, jc_jmx_objname_toString(st->name)); jc_sb_append_str(sb, mgmt_str(", className=")); jc_sb_append_str(sb, st->cls); }
  jc_sb_append_str(sb, mgmt_str("]")); return jc_sb_to_string(sb);
}
typedef struct { int64_t name, value; } jmx_attr;
void jc_jmx_attribute_init(int64_t self, int64_t name, int64_t value) {
  if (!self || !name) jc_throw_null();
  jmx_attr *st = (jmx_attr *)mgmt_salloc(self, sizeof(jmx_attr)); st->name = name; st->value = value;
}
int64_t jc_jmx_attribute_getName(int64_t self) { jmx_attr *st = (jmx_attr *)mgmt_state(self); return st ? st->name : 0; }
int64_t jc_jmx_attribute_getValue(int64_t self) { jmx_attr *st = (jmx_attr *)mgmt_state(self); return st ? st->value : 0; }
int32_t jc_jmx_attribute_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (!ka || !kb || strcmp(ka->name, "javax/management/Attribute") || strcmp(kb->name, "javax/management/Attribute")) return 0;
  jmx_attr *x = (jmx_attr *)mgmt_state(a), *y = (jmx_attr *)mgmt_state(b);
  return x && y && jc_str_equals(x->name, y->name) && jc_obj_equals(x->value, y->value);
}
int32_t jc_jmx_attribute_hashCode(int64_t self) {
  jmx_attr *x = (jmx_attr *)mgmt_state(self); return x ? jc_str_hashCode(x->name) ^ (x->value ? jc_obj_hashCode(x->value) : 0) : 0;
}
int64_t jc_jmx_attribute_toString(int64_t self) {
  jmx_attr *st = (jmx_attr *)mgmt_state(self); int64_t sb = jc_sb_new();
  if (st) { jc_sb_append_str(sb, st->name); jc_sb_append_str(sb, mgmt_str(" = ")); if (st->value) jc_sb_append_obj(sb, st->value); else jc_sb_append_str(sb, mgmt_str("null")); }
  return jc_sb_to_string(sb);
}
void jc_jmx_attrlist_init(int64_t s) { jc_list_init(s); }
void jc_jmx_attrlist_add(int64_t s, int64_t v) { (void)jc_list_add(s, v); }
void jc_jmx_attrlist_add_at(int64_t s, int32_t i, int64_t v) { jc_list_add_at(s, i, v); }
void jc_jmx_attrlist_set(int64_t s, int32_t i, int64_t v) { (void)jc_list_set(s, i, v); }
int64_t jc_jmx_attrlist_set_obj(int64_t s, int32_t i, int64_t v) { return jc_list_set(s, i, v); }
int32_t jc_jmx_attrlist_addAll_at(int64_t s, int32_t i, int64_t other) {
  if (!s || !other) jc_throw_null(); jc_list *src = (jc_list *)(intptr_t)other;
  for (int32_t j = 0; j < src->size; j++) jc_list_add_at(s, i + j, src->elems[j]); return src->size > 0;
}
void jc_jmx_vector_addElement(int64_t s, int64_t v) { (void)jc_list_add(s, v); }

/* Descriptor */
typedef struct { int32_t n, cap, immutable; int64_t *keys, *vals; } jmx_desc;
static jmx_desc *desc_of(int64_t self) {
  if (!self) jc_throw_null();
  jmx_desc *d = (jmx_desc *)mgmt_state(self);
  if (!d) { d = (jmx_desc *)GC_MALLOC(sizeof(jmx_desc)); memset(d, 0, sizeof *d); d->immutable = strstr(mgmt_class_c(self), "ImmutableDescriptor") != NULL; mgmt_set_state(self, d); }
  return d;
}
static int32_t desc_find(jmx_desc *d, const char *k) {
  for (int32_t i = 0; i < d->n; i++) { char *x = mgmt_utf8(d->keys[i]); if (x && !strcmp(x, k)) return i; }
  return -1;
}
static void desc_put(jmx_desc *d, const char *k, int64_t v) {
  int32_t i = desc_find(d, k); if (i >= 0) { d->vals[i] = v; return; }
  if (d->n == d->cap) { int nc = d->cap ? d->cap * 2 : 4; int64_t *nk = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc), *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc); if (d->n) { memcpy(nk, d->keys, 8 * (size_t)d->n); memcpy(nv, d->vals, 8 * (size_t)d->n); } d->keys = nk; d->vals = nv; d->cap = nc; }
  d->keys[d->n] = mgmt_str(k); d->vals[d->n++] = v;
}
void jc_jmx_desc_init_empty(int64_t s) { if (!s) jc_throw_null(); desc_of(s); }
void jc_jmx_desc_init_strings(int64_t s, int64_t arr) {
  jmx_desc *d = desc_of(s); int32_t n = mgmt_alen(arr);
  for (int32_t i = 0; i < n; i++) { char *str = mgmt_utf8(mgmt_aget(arr, i)); if (!str) continue; char *eq = strchr(str, '='); if (eq) { *eq = 0; desc_put(d, str, mgmt_str(eq + 1)); } else desc_put(d, str, mgmt_str("")); }
}
void jc_jmx_desc_init_arrays(int64_t s, int64_t keys, int64_t vals) {
  jmx_desc *d = desc_of(s); int32_t n = mgmt_alen(keys);
  for (int32_t i = 0; i < n; i++) { char *k = mgmt_utf8(mgmt_aget(keys, i)); if (k) desc_put(d, k, mgmt_aget(vals, i)); }
}
void jc_jmx_desc_init_map(int64_t s, int64_t map) {
  jmx_desc *d = desc_of(s); if (!map) return; jc_map *m = (jc_map *)(intptr_t)map;
  for (int32_t i = 0; i < m->size; i++) { char *k = mgmt_utf8(jc_obj_toString(m->keys[i])); if (k) desc_put(d, k, m->vals[i]); }
}
void jc_jmx_desc_init_copy(int64_t s, int64_t other) {
  jmx_desc *d = desc_of(s), *src = desc_of(other);
  for (int32_t i = 0; i < src->n; i++) { char *k = mgmt_utf8(src->keys[i]); if (k) desc_put(d, k, src->vals[i]); }
}
int64_t jc_jmx_desc_get(int64_t s, int64_t k) {
  jmx_desc *d = desc_of(s); char *ks = mgmt_utf8(k); int32_t i = desc_find(d, ks); return i >= 0 ? d->vals[i] : 0;
}
void jc_jmx_desc_set(int64_t s, int64_t k, int64_t v) {
  jmx_desc *d = desc_of(s); if (d->immutable) { mgmt_throw("javax/management/RuntimeOperationsException", "immutable"); return; }
  char *ks = mgmt_utf8(k); if (!ks) jc_throw_null(); desc_put(d, ks, v);
}
void jc_jmx_desc_remove(int64_t s, int64_t k) {
  jmx_desc *d = desc_of(s); if (d->immutable) return;
  int32_t i = desc_find(d, mgmt_utf8(k)); if (i < 0) return;
  for (int32_t j = i; j + 1 < d->n; j++) { d->keys[j] = d->keys[j + 1]; d->vals[j] = d->vals[j + 1]; } d->n--;
}
void jc_jmx_desc_setFields(int64_t s, int64_t keys, int64_t vals) {
  jmx_desc *d = desc_of(s); if (d->immutable) return; int32_t n = mgmt_alen(keys);
  for (int32_t i = 0; i < n; i++) { char *k = mgmt_utf8(mgmt_aget(keys, i)); if (k) desc_put(d, k, mgmt_aget(vals, i)); }
}
int64_t jc_jmx_desc_getFields(int64_t s) {
  jmx_desc *d = desc_of(s); int64_t a = mgmt_array("[Ljava/lang/String;", d->n);
  for (int32_t i = 0; i < d->n; i++) { int64_t sb = jc_sb_new(); jc_sb_append_str(sb, d->keys[i]); jc_sb_append_char(sb, '='); if (d->vals[i]) jc_sb_append_obj(sb, d->vals[i]); else jc_sb_append_str(sb, mgmt_str("null")); mgmt_aset(a, i, jc_sb_to_string(sb)); }
  return a;
}
int64_t jc_jmx_desc_getFieldNames(int64_t s) {
  jmx_desc *d = desc_of(s); int64_t a = mgmt_array("[Ljava/lang/String;", d->n);
  for (int32_t i = 0; i < d->n; i++) mgmt_aset(a, i, d->keys[i]); return a;
}
int64_t jc_jmx_desc_getFieldValues(int64_t s, int64_t names) {
  jmx_desc *d = desc_of(s); int32_t n = names ? mgmt_alen(names) : d->n;
  int64_t a = mgmt_array("[Ljava/lang/Object;", n);
  for (int32_t i = 0; i < n; i++) {
    int64_t v = d->vals[i < d->n ? i : 0];
    if (names) { char *k = mgmt_utf8(mgmt_aget(names, i)); int32_t x = desc_find(d, k); v = x >= 0 ? d->vals[x] : 0; }
    mgmt_aset(a, i, v);
  }
  return a;
}
int64_t jc_jmx_desc_clone(int64_t s) {
  int64_t o = mgmt_obj(strstr(mgmt_class_c(s), "ImmutableDescriptor") ? "javax/management/ImmutableDescriptor" : "javax/management/DescriptorSupport");
  if (o) jc_jmx_desc_init_copy(o, s); return o;
}
int32_t jc_jmx_desc_isValid(int64_t s) { (void)desc_of(s); return 1; }
int32_t jc_jmx_desc_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0;
  jmx_desc *x = desc_of(a), *y = desc_of(b); if (x->n != y->n) return 0;
  for (int32_t i = 0; i < x->n; i++) { int32_t j = desc_find(y, mgmt_utf8(x->keys[i])); if (j < 0 || !jc_obj_equals(x->vals[i], y->vals[j])) return 0; }
  return 1;
}
int32_t jc_jmx_desc_hashCode(int64_t s) {
  jmx_desc *d = desc_of(s); int32_t h = 0;
  for (int32_t i = 0; i < d->n; i++) { h += jc_str_hashCode(d->keys[i]); if (d->vals[i]) h += jc_obj_hashCode(d->vals[i]); }
  return h;
}
int64_t jc_jmx_desc_toString(int64_t s) {
  jmx_desc *d = desc_of(s); int64_t sb = jc_sb_new(); jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < d->n; i++) { if (i) jc_sb_append_str(sb, mgmt_str(", ")); jc_sb_append_str(sb, d->keys[i]); jc_sb_append_char(sb, '='); if (d->vals[i]) jc_sb_append_obj(sb, d->vals[i]); else jc_sb_append_str(sb, mgmt_str("null")); }
  jc_sb_append_char(sb, '}'); return jc_sb_to_string(sb);
}
int64_t jc_jmx_desc_union(int64_t arr) {
  int64_t o = mgmt_obj("javax/management/ImmutableDescriptor"); if (!o) return 0;
  jmx_desc *d = desc_of(o); d->immutable = 1; int32_t n = mgmt_alen(arr);
  for (int32_t i = 0; i < n; i++) { int64_t x = mgmt_aget(arr, i); if (!x) continue; jmx_desc *s = desc_of(x); for (int32_t j = 0; j < s->n; j++) { char *k = mgmt_utf8(s->keys[j]); if (k) desc_put(d, k, s->vals[j]); } }
  return o;
}
static int64_t empty_desc(void) { return jc_mgmt_const(1); }

/* MBean metadata */
typedef struct { int64_t name, desc, descriptor; } jmx_feat;
typedef struct { jmx_feat b; int64_t type; int32_t rd, wr, is; } jmx_ai;
typedef struct { jmx_feat b; int64_t type; } jmx_pi;
typedef struct { jmx_feat b; int64_t sig, ret; int32_t impact; } jmx_opi;
typedef struct { jmx_feat b; int64_t sig; } jmx_ci;
typedef struct { jmx_feat b; int64_t types; } jmx_ni;
typedef struct { int64_t cls, desc, attrs, ctors, ops, notifs, descriptor; } jmx_mi;
static jmx_feat *feat_init(int64_t self, int64_t n, int64_t d, int64_t desc) {
  if (!self || !n || !d) jc_throw_null();
  jmx_feat *f = (jmx_feat *)mgmt_salloc(self, 64);
  f->name = n; f->desc = d; f->descriptor = desc ? desc : empty_desc(); return f;
}
int64_t jc_jmx_feature_getName(int64_t s) { jmx_feat *f = (jmx_feat *)mgmt_state(s); return f ? f->name : 0; }
int64_t jc_jmx_feature_getDescription(int64_t s) { jmx_feat *f = (jmx_feat *)mgmt_state(s); return f ? f->desc : 0; }
int64_t jc_jmx_feature_getDescriptor(int64_t s) { jmx_feat *f = (jmx_feat *)mgmt_state(s); return f ? (f->descriptor ? f->descriptor : empty_desc()) : 0; }
int32_t jc_jmx_feature_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (!ka || !kb || strcmp(ka->name, kb->name)) return 0;
  jmx_feat *x = (jmx_feat *)mgmt_state(a), *y = (jmx_feat *)mgmt_state(b);
  if (!x || !y) return 0;
  if (!jc_str_equals(x->name, y->name) || !jc_str_equals(x->desc, y->desc) || !jc_jmx_desc_equals(x->descriptor, y->descriptor)) return 0;
  if (!strcmp(ka->name, "javax/management/MBeanAttributeInfo")) {
    jmx_ai *p = (jmx_ai *)x, *q = (jmx_ai *)y;
    return jc_str_equals(p->type, q->type) && p->rd == q->rd && p->wr == q->wr && p->is == q->is;
  }
  if (!strcmp(ka->name, "javax/management/MBeanParameterInfo")) return jc_str_equals(((jmx_pi *)x)->type, ((jmx_pi *)y)->type);
  if (!strcmp(ka->name, "javax/management/MBeanOperationInfo")) {
    jmx_opi *p = (jmx_opi *)x, *q = (jmx_opi *)y;
    return jc_str_equals(p->ret, q->ret) && p->impact == q->impact && mgmt_alen(p->sig) == mgmt_alen(q->sig);
  }
  return 1;
}
int32_t jc_jmx_feature_hashCode(int64_t s) {
  jmx_feat *f = (jmx_feat *)mgmt_state(s); if (!f) return 0;
  int32_t h = jc_str_hashCode(f->name) * 31 + jc_str_hashCode(f->desc);
  return f->descriptor ? h * 31 + jc_jmx_desc_hashCode(f->descriptor) : h;
}
int64_t jc_jmx_feature_toString(int64_t s) {
  jmx_feat *f = (jmx_feat *)mgmt_state(s); int64_t sb = jc_sb_new();
  const char *cn = mgmt_class_c(s), *base = strrchr(cn, '/'); base = base ? base + 1 : cn;
  jc_sb_append_str(sb, mgmt_str(base)); jc_sb_append_str(sb, mgmt_str("[name="));
  if (f) jc_sb_append_str(sb, f->name); jc_sb_append_char(sb, ']'); return jc_sb_to_string(sb);
}
static const char *desc_next(const char **pp, char *buf, size_t n) {
  const char *p = *pp, *s = p; while (*p == '[') p++;
  if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; } else if (*p) p++;
  *pp = p; size_t l = (size_t)(p - s); if (l >= n) l = n - 1; memcpy(buf, s, l); buf[l] = 0; return buf;
}
static int64_t type_from_desc(const char *d, size_t n) {
  char buf[512]; size_t k = 0, i = 0; int dims = 0;
  while (i < n && d[i] == '[') { dims++; i++; }
  if (i < n && d[i] == 'L') {
    i++; size_t e = n; if (e > i && d[e - 1] == ';') e--;
    for (; i < e && k + 2 < sizeof buf; i++) buf[k++] = d[i] == '/' ? '.' : d[i];
  } else if (i < n) {
    const char *t = d[i] == 'Z' ? "boolean" : d[i] == 'B' ? "byte" : d[i] == 'C' ? "char" : d[i] == 'S' ? "short" :
                    d[i] == 'I' ? "int" : d[i] == 'J' ? "long" : d[i] == 'F' ? "float" : d[i] == 'D' ? "double" : d[i] == 'V' ? "void" : "";
    k = (size_t)snprintf(buf, sizeof buf, "%s", t);
  }
  for (int j = 0; j < dims; j++) { buf[k++] = '['; buf[k++] = ']'; }
  buf[k] = 0; return mgmt_str(buf);
}
static int64_t type_from_str(const char *d) { return type_from_desc(d, strlen(d)); }
static int64_t param_news(const char *desc) {
  const char *p = strchr(desc, '('); if (p) p++; else p = desc;
  int32_t n = 0; const char *s = p; char tmp[512];
  while (*s && *s != ')') { desc_next(&s, tmp, sizeof tmp); n++; }
  int64_t a = mgmt_array("[Ljavax/management/MBeanParameterInfo;", n);
  s = p;
  for (int32_t i = 0; i < n; i++) {
    desc_next(&s, tmp, sizeof tmp); int64_t tn = type_from_str(tmp);
    int64_t o = mgmt_obj("javax/management/MBeanParameterInfo");
    jmx_pi *pi = (jmx_pi *)feat_init(o, mgmt_str(""), mgmt_str(""), 0);
    pi->type = tn ? tn : mgmt_str(""); mgmt_aset(a, i, o);
  }
  return a;
}
static int64_t member_ret_type(int64_t m) {
  const char *d = jc_member_desc_c(m), *p = strchr(d, ')'); return p ? type_from_str(p + 1) : mgmt_str("void");
}
void jc_jmx_attrinfo_init_desc(int64_t s, int64_t n, int64_t t, int64_t d, int32_t rd, int32_t wr, int32_t is, int64_t desc) {
  jmx_ai *x = (jmx_ai *)feat_init(s, n, d, desc); x->type = t ? t : mgmt_str("java.lang.Object"); x->rd = rd != 0; x->wr = wr != 0; x->is = is != 0;
}
void jc_jmx_attrinfo_init(int64_t s, int64_t n, int64_t t, int64_t d, int32_t rd, int32_t wr, int32_t is) {
  jc_jmx_attrinfo_init_desc(s, n, t, d, rd, wr, is, 0);
}
void jc_jmx_attrinfo_init_methods(int64_t s, int64_t n, int64_t d, int64_t g, int64_t st) {
  int64_t t = 0; int32_t rd = g != 0, wr = st != 0, is = 0;
  if (g) { const char *gn = jc_member_name_c(g); if (gn && !strncmp(gn, "is", 2)) is = 1; t = member_ret_type(g); }
  else if (st) { const char *md = jc_member_desc_c(st), *p = strchr(md, '('); if (p) { p++; char tmp[512]; desc_next(&p, tmp, sizeof tmp); t = type_from_str(tmp); } }
  jc_jmx_attrinfo_init(s, n, t ? t : mgmt_str("java.lang.Object"), d, rd, wr, is);
}
int64_t jc_jmx_attrinfo_clone(int64_t s) {
  jmx_ai *x = (jmx_ai *)mgmt_state(s); if (!x) return 0;
  int64_t o = mgmt_obj("javax/management/MBeanAttributeInfo");
  jc_jmx_attrinfo_init_desc(o, x->b.name, x->type, x->b.desc, x->rd, x->wr, x->is, x->b.descriptor); return o;
}
int64_t jc_jmx_attrinfo_getType(int64_t s) { jmx_ai *x = (jmx_ai *)mgmt_state(s); return x ? x->type : 0; }
int32_t jc_jmx_attrinfo_isReadable(int64_t s) { jmx_ai *x = (jmx_ai *)mgmt_state(s); return x ? x->rd : 0; }
int32_t jc_jmx_attrinfo_isWritable(int64_t s) { jmx_ai *x = (jmx_ai *)mgmt_state(s); return x ? x->wr : 0; }
int32_t jc_jmx_attrinfo_isIs(int64_t s) { jmx_ai *x = (jmx_ai *)mgmt_state(s); return x ? x->is : 0; }
void jc_jmx_paraminfo_init_desc(int64_t s, int64_t n, int64_t t, int64_t d, int64_t desc) {
  jmx_pi *x = (jmx_pi *)feat_init(s, n, d, desc); x->type = t;
}
void jc_jmx_paraminfo_init(int64_t s, int64_t n, int64_t t, int64_t d) { jc_jmx_paraminfo_init_desc(s, n, t, d, 0); }
int64_t jc_jmx_paraminfo_clone(int64_t s) {
  jmx_pi *x = (jmx_pi *)mgmt_state(s); if (!x) return 0;
  int64_t o = mgmt_obj("javax/management/MBeanParameterInfo"); jc_jmx_paraminfo_init_desc(o, x->b.name, x->type, x->b.desc, x->b.descriptor); return o;
}
int64_t jc_jmx_paraminfo_getType(int64_t s) { jmx_pi *x = (jmx_pi *)mgmt_state(s); return x ? x->type : 0; }
void jc_jmx_opinfo_init_desc(int64_t s, int64_t n, int64_t d, int64_t sig, int64_t ret, int32_t impact, int64_t desc) {
  jmx_opi *x = (jmx_opi *)feat_init(s, n, d, desc); x->sig = sig; x->ret = ret; x->impact = impact;
}
void jc_jmx_opinfo_init(int64_t s, int64_t n, int64_t d, int64_t sig, int64_t ret, int32_t impact) { jc_jmx_opinfo_init_desc(s, n, d, sig, ret, impact, 0); }
void jc_jmx_opinfo_init_method(int64_t s, int64_t d, int64_t m) {
  if (!m) jc_throw_null(); const char *md = jc_member_desc_c(m), *p = strchr(md, ')');
  jc_jmx_opinfo_init(s, mgmt_str(jc_member_name_c(m)), d, param_news(md), p ? type_from_str(p + 1) : mgmt_str("void"), 1);
}
int64_t jc_jmx_opinfo_clone(int64_t s) {
  jmx_opi *x = (jmx_opi *)mgmt_state(s); if (!x) return 0;
  int64_t o = mgmt_obj("javax/management/MBeanOperationInfo"); jc_jmx_opinfo_init_desc(o, x->b.name, x->b.desc, x->sig, x->ret, x->impact, x->b.descriptor); return o;
}
int64_t jc_jmx_opinfo_getReturnType(int64_t s) { jmx_opi *x = (jmx_opi *)mgmt_state(s); return x ? x->ret : 0; }
int64_t jc_jmx_opinfo_getSignature(int64_t s) { jmx_opi *x = (jmx_opi *)mgmt_state(s); return x ? x->sig : 0; }
int32_t jc_jmx_opinfo_getImpact(int64_t s) { jmx_opi *x = (jmx_opi *)mgmt_state(s); return x ? x->impact : 0; }
void jc_jmx_ctorinfo_init_desc(int64_t s, int64_t n, int64_t d, int64_t sig, int64_t desc) {
  jmx_ci *x = (jmx_ci *)feat_init(s, n, d, desc); x->sig = sig;
}
void jc_jmx_ctorinfo_init(int64_t s, int64_t n, int64_t d, int64_t sig) { jc_jmx_ctorinfo_init_desc(s, n, d, sig, 0); }
void jc_jmx_ctorinfo_init_ctor(int64_t s, int64_t d, int64_t ctor) {
  if (!ctor) jc_throw_null(); jc_jmx_ctorinfo_init(s, mgmt_str("<init>"), d, param_news(jc_member_desc_c(ctor)));
}
int64_t jc_jmx_ctorinfo_clone(int64_t s) {
  jmx_ci *x = (jmx_ci *)mgmt_state(s); if (!x) return 0;
  int64_t o = mgmt_obj("javax/management/MBeanConstructorInfo"); jc_jmx_ctorinfo_init_desc(o, x->b.name, x->b.desc, x->sig, x->b.descriptor); return o;
}
int64_t jc_jmx_ctorinfo_getSignature(int64_t s) { jmx_ci *x = (jmx_ci *)mgmt_state(s); return x ? x->sig : 0; }
void jc_jmx_notifinfo_init_desc(int64_t s, int64_t types, int64_t n, int64_t d, int64_t desc) {
  jmx_ni *x = (jmx_ni *)feat_init(s, n, d, desc); x->types = types ? types : mgmt_array("[Ljava/lang/String;", 0);
}
void jc_jmx_notifinfo_init(int64_t s, int64_t types, int64_t n, int64_t d) { jc_jmx_notifinfo_init_desc(s, types, n, d, 0); }
int64_t jc_jmx_notifinfo_clone(int64_t s) {
  jmx_ni *x = (jmx_ni *)mgmt_state(s); if (!x) return 0;
  int64_t o = mgmt_obj("javax/management/MBeanNotificationInfo"); jc_jmx_notifinfo_init_desc(o, x->types, x->b.name, x->b.desc, x->b.descriptor); return o;
}
int64_t jc_jmx_notifinfo_getNotifTypes(int64_t s) { jmx_ni *x = (jmx_ni *)mgmt_state(s); return x ? x->types : 0; }
static int64_t mi_new(int64_t cls, int64_t desc, int64_t attrs, int64_t ctors, int64_t ops, int64_t notifs, int64_t descriptor) {
  int64_t o = mgmt_obj("javax/management/MBeanInfo"); if (!o) return 0;
  jmx_mi *m = (jmx_mi *)mgmt_salloc(o, sizeof(jmx_mi));
  m->cls = cls ? cls : mgmt_str(""); m->desc = desc ? desc : mgmt_str("");
  m->attrs = attrs ? attrs : mgmt_array("[Ljavax/management/MBeanAttributeInfo;", 0);
  m->ctors = ctors ? ctors : mgmt_array("[Ljavax/management/MBeanConstructorInfo;", 0);
  m->ops = ops ? ops : mgmt_array("[Ljavax/management/MBeanOperationInfo;", 0);
  m->notifs = notifs ? notifs : mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  m->descriptor = descriptor ? descriptor : empty_desc(); return o;
}
void jc_jmx_mbeaninfo_init_desc(int64_t s, int64_t cls, int64_t desc, int64_t attrs, int64_t ctors, int64_t ops, int64_t notifs, int64_t descriptor) {
  if (!s) jc_throw_null();
  jmx_mi *m = (jmx_mi *)mgmt_salloc(s, sizeof(jmx_mi));
  m->cls = cls; m->desc = desc; m->attrs = attrs ? attrs : mgmt_array("[Ljavax/management/MBeanAttributeInfo;", 0);
  m->ctors = ctors ? ctors : mgmt_array("[Ljavax/management/MBeanConstructorInfo;", 0);
  m->ops = ops ? ops : mgmt_array("[Ljavax/management/MBeanOperationInfo;", 0);
  m->notifs = notifs ? notifs : mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  m->descriptor = descriptor ? descriptor : empty_desc();
}
void jc_jmx_mbeaninfo_init(int64_t s, int64_t cls, int64_t desc, int64_t attrs, int64_t ctors, int64_t ops, int64_t notifs) {
  jc_jmx_mbeaninfo_init_desc(s, cls, desc, attrs, ctors, ops, notifs, 0);
}
int64_t jc_jmx_mbeaninfo_clone(int64_t s) {
  jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? mi_new(m->cls, m->desc, m->attrs, m->ctors, m->ops, m->notifs, m->descriptor) : 0;
}
int64_t jc_jmx_mbeaninfo_getClassName(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->cls : 0; }
int64_t jc_jmx_mbeaninfo_getDescription(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->desc : 0; }
int64_t jc_jmx_mbeaninfo_getAttributes(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->attrs : 0; }
int64_t jc_jmx_mbeaninfo_getOperations(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->ops : 0; }
int64_t jc_jmx_mbeaninfo_getConstructors(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->ctors : 0; }
int64_t jc_jmx_mbeaninfo_getNotifications(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->notifs : 0; }
int64_t jc_jmx_mbeaninfo_getDescriptor(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? m->descriptor : 0; }
int64_t jc_jmx_mbeaninfo_toString(int64_t s) {
  jmx_mi *m = (jmx_mi *)mgmt_state(s); int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str("MBeanInfo[className=")); if (m) jc_sb_append_str(sb, m->cls); jc_sb_append_str(sb, mgmt_str("]")); return jc_sb_to_string(sb);
}
int32_t jc_jmx_mbeaninfo_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0; jmx_mi *x = (jmx_mi *)mgmt_state(a), *y = (jmx_mi *)mgmt_state(b);
  return x && y && jc_str_equals(x->cls, y->cls) && jc_str_equals(x->desc, y->desc);
}
int32_t jc_jmx_mbeaninfo_hashCode(int64_t s) { jmx_mi *m = (jmx_mi *)mgmt_state(s); return m ? jc_str_hashCode(m->cls) * 31 + jc_str_hashCode(m->desc) : 0; }

/* Events and notifications */
void jc_jmx_event_init(int64_t s, int64_t src) { if (!s || !src) jc_throw_null(); *(int64_t *)((char *)(intptr_t)s + 8) = src; }
int64_t jc_jmx_event_getSource(int64_t s) { return s ? *(int64_t *)((char *)(intptr_t)s + 8) : 0; }
void jc_jmx_event_setSource(int64_t s, int64_t src) { if (!src) jc_throw_null(); *(int64_t *)((char *)(intptr_t)s + 8) = src; }
int64_t jc_jmx_event_toString(int64_t s) {
  int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str(mgmt_class_c(s))); jc_sb_append_str(sb, mgmt_str("[source="));
  int64_t src = jc_jmx_event_getSource(s); if (src) jc_sb_append_obj(sb, src); else jc_sb_append_str(sb, mgmt_str("null"));
  jc_sb_append_char(sb, ']'); return jc_sb_to_string(sb);
}
typedef struct { int64_t type, msg, data, seq, time; } jmx_notif;
static jmx_notif *notif_of(int64_t s) {
  if (!s) { jc_throw_null(); return NULL; }
  jmx_notif *n = *(jmx_notif **)((char *)(intptr_t)s + 16);
  if (!n) { n = (jmx_notif *)GC_MALLOC(sizeof(jmx_notif)); memset(n, 0, sizeof *n); *(jmx_notif **)((char *)(intptr_t)s + 16) = n; }
  return n;
}
void jc_jmx_notif_init(int64_t s, int64_t type, int64_t src, int64_t seq) {
  if (!s || !type || !src) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)s + 8) = src; jmx_notif *n = notif_of(s);
  n->type = type; n->seq = seq; n->time = jc_system_currentTimeMillis(); n->msg = 0; n->data = 0;
}
void jc_jmx_notif_init_msg(int64_t s, int64_t t, int64_t src, int64_t seq, int64_t msg) { jc_jmx_notif_init(s, t, src, seq); notif_of(s)->msg = msg; }
void jc_jmx_notif_init_seq(int64_t s, int64_t t, int64_t src, int64_t seq, int64_t time) { jc_jmx_notif_init(s, t, src, seq); notif_of(s)->time = time; }
void jc_jmx_notif_init_seq_msg(int64_t s, int64_t t, int64_t src, int64_t seq, int64_t time, int64_t msg) { jc_jmx_notif_init(s, t, src, seq); jmx_notif *n = notif_of(s); n->time = time; n->msg = msg; }
int64_t jc_jmx_notif_getSeq(int64_t s) { return notif_of(s)->seq; }
void jc_jmx_notif_setSeq(int64_t s, int64_t v) { notif_of(s)->seq = v; }
int64_t jc_jmx_notif_getType(int64_t s) { return notif_of(s)->type; }
int64_t jc_jmx_notif_getTime(int64_t s) { return notif_of(s)->time; }
void jc_jmx_notif_setTime(int64_t s, int64_t v) { notif_of(s)->time = v; }
int64_t jc_jmx_notif_getMsg(int64_t s) { return notif_of(s)->msg; }
int64_t jc_jmx_notif_getUserData(int64_t s) { return notif_of(s)->data; }
void jc_jmx_notif_setUserData(int64_t s, int64_t v) { notif_of(s)->data = v; }
int64_t jc_jmx_notif_toString(int64_t s) {
  jmx_notif *n = notif_of(s); int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str("Notification[type="));
  if (n->type) jc_sb_append_str(sb, n->type); jc_sb_append_str(sb, mgmt_str(",source="));
  int64_t src = jc_jmx_event_getSource(s); if (src) jc_sb_append_obj(sb, src);
  jc_sb_append_str(sb, mgmt_str(",seq=")); jc_sb_append_long(sb, n->seq); jc_sb_append_char(sb, ']'); return jc_sb_to_string(sb);
}
typedef struct jmx_listener_entry { int64_t listener, filter, handback; struct jmx_listener_entry *next; } jmx_listener_entry;
typedef struct { int64_t info; jmx_listener_entry *listeners; } jmx_nbs_state;
static jmx_nbs_state *nbs_of(int64_t s) {
  if (!s) { jc_throw_null(); return NULL; }
  if (is_platform_bean(s)) {
    mgmt_bean_state *b = (mgmt_bean_state *)mgmt_state(s);
    if (!b->nbs) {
      jmx_nbs_state *ns = (jmx_nbs_state *)GC_MALLOC(sizeof(jmx_nbs_state));
      memset(ns, 0, sizeof(*ns));
      ns->info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
      b->nbs = ns;
    }
    return (jmx_nbs_state *)b->nbs;
  }
  jmx_nbs_state *st = (jmx_nbs_state *)mgmt_state(s);
  if (!st) st = (jmx_nbs_state *)mgmt_salloc(s, sizeof(jmx_nbs_state));
  return st;
}
void jc_jmx_nbs_init(int64_t s) { jmx_nbs_state *st = nbs_of(s); st->info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0); st->listeners = NULL; }
void jc_jmx_nbs_init_exec(int64_t s, int64_t e) { (void)e; jc_jmx_nbs_init(s); }
void jc_jmx_nbs_init_info(int64_t s, int64_t i) { jmx_nbs_state *st = nbs_of(s); st->info = i ? i : mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0); st->listeners = NULL; }
void jc_jmx_nbs_init_exec_info(int64_t s, int64_t e, int64_t i) { (void)e; jc_jmx_nbs_init_info(s, i); }
void jc_jmx_nbs_add(int64_t s, int64_t l, int64_t f, int64_t h) {
  if (!l) jc_throw_null(); jmx_nbs_state *st = nbs_of(s);
  for (jmx_listener_entry *e = st->listeners; e; e = e->next) if (e->listener == l && e->filter == f && e->handback == h) return;
  jmx_listener_entry *e = (jmx_listener_entry *)GC_MALLOC(sizeof(jmx_listener_entry)); e->listener = l; e->filter = f; e->handback = h; e->next = st->listeners; st->listeners = e;
}
void jc_jmx_nbs_remove(int64_t s, int64_t l) {
  jmx_nbs_state *st = nbs_of(s); jmx_listener_entry **pp = &st->listeners; int rem = 0;
  while (*pp) { if ((*pp)->listener == l) { *pp = (*pp)->next; rem = 1; } else pp = &(*pp)->next; }
  if (!rem) mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
}
void jc_jmx_nbs_remove_all(int64_t s, int64_t l, int64_t f, int64_t h) {
  jmx_nbs_state *st = nbs_of(s); jmx_listener_entry **pp = &st->listeners; int rem = 0;
  while (*pp) { jmx_listener_entry *e = *pp; if (e->listener == l && e->filter == f && e->handback == h) { *pp = e->next; rem = 1; } else pp = &e->next; }
  if (!rem) mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
}
int64_t jc_jmx_nbs_getInfo(int64_t s) {
  jmx_nbs_state *st = nbs_of(s);
  if (!st->info) st->info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  if (is_platform_bean(s) && mgmt_alen(st->info) == 0) {
    mgmt_bean_state *b = (mgmt_bean_state *)mgmt_state(s);
    int64_t types, info;
    if (b->kind == MGMT_MEMORY) {
      types = mgmt_array("[Ljava/lang/String;", 2);
      mgmt_aset(types, 0, mgmt_str("java.management.memory.threshold.exceeded"));
      mgmt_aset(types, 1, mgmt_str("java.management.memory.collection.threshold.exceeded"));
      info = mgmt_obj("javax/management/MBeanNotificationInfo");
      jc_jmx_notifinfo_init(info, types, mgmt_str("javax.management.Notification"), mgmt_str("Memory notification"));
      st->info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 1);
      mgmt_aset(st->info, 0, info);
    } else if (b->kind == MGMT_GC) {
      types = mgmt_array("[Ljava/lang/String;", 1);
      mgmt_aset(types, 0, mgmt_str("com.sun.management.gc.notification"));
      info = mgmt_obj("javax/management/MBeanNotificationInfo");
      jc_jmx_notifinfo_init(info, types, mgmt_str("javax.management.Notification"), mgmt_str("GC notification"));
      st->info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 1);
      mgmt_aset(st->info, 0, info);
    }
  }
  return st->info;
}
int32_t jc_jmx_nfs_enabled(int64_t self, int64_t notif);
static void dispatch_listener(jmx_listener_entry *e, int64_t notif) {
  if (e->filter) {
    jc_class *fk = jc_class_of(e->filter); int32_t ok = 1;
    if (fk && !strcmp(fk->name, "javax/management/NotificationFilterSupport")) ok = jc_jmx_nfs_enabled(e->filter, notif);
    else {
      jc_class *ff = jc_class_for_name("javax/management/NotificationFilter");
      void *fn = ff ? jc_itab_lookup_opt(fk, ff, "isNotificationEnabled", "(Ljavax/management/Notification;)Z") : NULL;
      if (fn) ok = ((int32_t (*)(int64_t, int64_t))fn)(e->filter, notif);
    }
    if (!ok) return;
  }
  jc_class *li = jc_class_for_name("javax/management/NotificationListener");
  void *fn = li ? jc_itab_lookup_opt(jc_class_of(e->listener), li, "handleNotification", "(Ljavax/management/Notification;Ljava/lang/Object;)V") : NULL;
  if (fn) ((void (*)(int64_t, int64_t, int64_t))fn)(e->listener, notif, e->handback);
}
static void forward_notification(int64_t source, int64_t notif);
void jc_jmx_nbs_send(int64_t self, int64_t notif) {
  if (!self || !notif) jc_throw_null(); jmx_nbs_state *st = nbs_of(self);
  int32_t bridged = 0;
  for (jmx_listener_entry *e = st->listeners; e; e = e->next) {
    jc_class *lk = jc_class_of(e->listener);
    if (lk != NULL && lk->name != NULL && strcmp(lk->name, "jc/JmxListener") == 0) bridged = 1;
    dispatch_listener(e, notif);
  }
  int64_t src = jc_jmx_event_getSource(notif);
  if (!bridged) forward_notification(self, notif);
  if (src && src != self) forward_notification(src, notif);
}
typedef struct { int64_t types; } jmx_nfs_state;
void jc_jmx_nfs_init(int64_t s) { jmx_nfs_state *st = (jmx_nfs_state *)mgmt_salloc(s, sizeof(jmx_nfs_state)); st->types = mgmt_obj("java/util/Vector"); if (st->types) jc_list_init(st->types); }
static jmx_nfs_state *nfs_of(int64_t s) { jmx_nfs_state *st = (jmx_nfs_state *)mgmt_state(s); if (!st) { jc_jmx_nfs_init(s); st = (jmx_nfs_state *)mgmt_state(s); } return st; }
int32_t jc_jmx_nfs_enabled(int64_t self, int64_t notif) {
  if (!notif) jc_throw_null(); jmx_notif *n = notif_of(notif); jmx_nfs_state *st = nfs_of(self);
  if (!n->type || !st->types) return 0; jc_list *l = (jc_list *)(intptr_t)st->types;
  for (int32_t i = 0; i < l->size; i++) if (jc_str_equals(l->elems[i], n->type)) return 1; return 0;
}
void jc_jmx_nfs_enable(int64_t s, int64_t t) {
  if (!t) jc_throw_null(); jmx_nfs_state *st = nfs_of(s); jc_list *l = (jc_list *)(intptr_t)st->types;
  for (int32_t i = 0; i < l->size; i++) if (jc_str_equals(l->elems[i], t)) return; jc_list_add(st->types, t);
}
void jc_jmx_nfs_disable(int64_t s, int64_t t) {
  if (!t) jc_throw_null(); jmx_nfs_state *st = nfs_of(s); jc_list *l = (jc_list *)(intptr_t)st->types;
  for (int32_t i = 0; i < l->size; i++) if (jc_str_equals(l->elems[i], t)) { for (int32_t j = i; j + 1 < l->size; j++) l->elems[j] = l->elems[j + 1]; l->size--; return; }
}
void jc_jmx_nfs_disableAll(int64_t s) { jmx_nfs_state *st = nfs_of(s); if (st->types) jc_list_init(st->types); }
int64_t jc_jmx_nfs_getTypes(int64_t s) { return nfs_of(s)->types; }
typedef struct { int64_t an, at, ov, nv; } jmx_acn;
void jc_jmx_acn_init(int64_t s, int64_t src, int64_t seq, int64_t time, int64_t msg, int64_t an, int64_t at, int64_t ov, int64_t nv) {
  jc_jmx_notif_init_seq_msg(s, mgmt_str("jmx.attribute.change"), src, seq, time, msg);
  jmx_acn *st = (jmx_acn *)GC_MALLOC(sizeof(jmx_acn)); st->an = an; st->at = at; st->ov = ov; st->nv = nv;
  *(jmx_acn **)((char *)(intptr_t)s + 24) = st;
}
static jmx_acn *acn_of(int64_t s) { return s ? *(jmx_acn **)((char *)(intptr_t)s + 24) : NULL; }
int64_t jc_jmx_acn_getName(int64_t s) { jmx_acn *a = acn_of(s); return a ? a->an : 0; }
int64_t jc_jmx_acn_getType(int64_t s) { jmx_acn *a = acn_of(s); return a ? a->at : 0; }
int64_t jc_jmx_acn_getOld(int64_t s) { jmx_acn *a = acn_of(s); return a ? a->ov : 0; }
int64_t jc_jmx_acn_getNew(int64_t s) { jmx_acn *a = acn_of(s); return a ? a->nv : 0; }

/* Reflection helpers and StandardMBean */
static int32_t method_public(int64_t m, int need_impl) {
  int32_t mods = jc_reflect_member_modifiers(m);
  if (!(mods & 1) || (mods & 8)) return 0;
  if (need_impl && (mods & 0x400)) return 0;
  return 1;
}
static int64_t find_method_cls(int64_t cls, const char *name, const char *desc, int32_t argc, int need_impl) {
  if (!cls) return 0;
  int64_t ms = jc_reflect_getDeclaredMethods(cls); int32_t n = mgmt_alen(ms);
  for (int32_t i = 0; i < n; i++) {
    int64_t m = mgmt_aget(ms, i); if (!m) continue;
    const char *mn = jc_member_name_c(m), *md = jc_member_desc_c(m);
    if (!mn || strcmp(mn, name)) continue;
    if (desc && (!md || strcmp(md, desc))) continue;
    if (argc >= 0 && jc_reflect_member_param_count(m) != argc) continue;
    if (!method_public(m, need_impl)) continue;
    return m;
  }
  return 0;
}
static int64_t find_method_walk(int64_t cls, const char *name, const char *desc, int32_t argc, int need_impl) {
  for (int64_t c = cls; c; ) {
    int64_t m = find_method_cls(c, name, desc, argc, need_impl); if (m) return m;
    jc_class *k = (jc_class *)(intptr_t)c; if (k->name && !strcmp(k->name, "java/lang/Object")) break; c = (int64_t)(intptr_t)k->super;
  }
  return 0;
}
static int64_t invoke_noargs(int64_t m, int64_t recv) { return jc_reflect_method_invoke(m, recv, mgmt_array("[Ljava/lang/Object;", 0)); }
static int64_t getter_for(int64_t cls, const char *attr, int32_t *is_is) {
  if (!cls || !attr) return 0; char name[256];
  snprintf(name, sizeof name, "get%s", attr); int64_t m = find_method_walk(cls, name, NULL, 0, 0);
  if (m) { if (is_is) *is_is = 0; return m; }
  snprintf(name, sizeof name, "is%s", attr); m = find_method_walk(cls, name, NULL, 0, 0);
  if (m) { if (is_is) *is_is = 1; return m; }
  if (attr[0]) { char low[256]; size_t n = strlen(attr); if (n >= sizeof low) n = sizeof low - 1; memcpy(low, attr, n + 1); low[0] = (low[0] >= 'A' && low[0] <= 'Z') ? low[0] + 32 : low[0];
    snprintf(name, sizeof name, "get%s", low); m = find_method_walk(cls, name, NULL, 0, 0); if (m) { if (is_is) *is_is = 0; return m; }
    snprintf(name, sizeof name, "is%s", low); m = find_method_walk(cls, name, NULL, 0, 0); if (m) { if (is_is) *is_is = 1; return m; }
  }
  return 0;
}
static int64_t setter_for(int64_t cls, const char *attr) {
  if (!cls || !attr) return 0; char name[256]; snprintf(name, sizeof name, "set%s", attr);
  int64_t m = find_method_walk(cls, name, NULL, 1, 0); if (m) return m;
  if (attr[0]) { char low[256]; size_t n = strlen(attr); if (n >= sizeof low) n = sizeof low - 1; memcpy(low, attr, n + 1); low[0] = (low[0] >= 'A' && low[0] <= 'Z') ? low[0] + 32 : low[0]; snprintf(name, sizeof name, "set%s", low); return find_method_walk(cls, name, NULL, 1, 0); }
  return 0;
}
static int32_t dynamic_get(int64_t obj, int64_t attr, int64_t *out) {
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean"); if (!iface) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;"); if (!fn) return 0;
  *out = ((int64_t (*)(int64_t, int64_t))fn)(obj, attr); return 1;
}
static int32_t dynamic_set(int64_t obj, int64_t attr) {
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean"); if (!iface) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "setAttribute", "(Ljavax/management/Attribute;)V"); if (!fn) return 0;
  ((void (*)(int64_t, int64_t))fn)(obj, attr); return 1;
}
static int32_t dynamic_get_attrs(int64_t obj, int64_t names, int64_t *out) {
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean"); if (!iface) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "getAttributes", "([Ljava/lang/String;)Ljavax/management/AttributeList;"); if (!fn) return 0;
  *out = ((int64_t (*)(int64_t, int64_t))fn)(obj, names); return 1;
}
static int32_t dynamic_set_attrs(int64_t obj, int64_t attrs, int64_t *out) {
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean"); if (!iface) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "setAttributes", "(Ljavax/management/AttributeList;)Ljavax/management/AttributeList;"); if (!fn) return 0;
  *out = ((int64_t (*)(int64_t, int64_t))fn)(obj, attrs); return 1;
}
static int32_t dynamic_invoke(int64_t obj, int64_t op, int64_t args, int64_t sig, int64_t *out) {
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean"); if (!iface) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "invoke", "(Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;"); if (!fn) return 0;
  *out = ((int64_t (*)(int64_t, int64_t, int64_t, int64_t))fn)(obj, op, args, sig); return 1;
}
static int32_t dynamic_info(int64_t obj, int64_t *out) {
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean"); if (!iface) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "getMBeanInfo", "()Ljavax/management/MBeanInfo;"); if (!fn) return 0;
  *out = ((int64_t (*)(int64_t))fn)(obj); return 1;
}
static int64_t build_info_from_class(int64_t cls, const char *cname) {
  typedef struct { char *name; int64_t g, s; int32_t is; } attr;
  attr attrs[128]; int32_t na = 0, no = 0; int64_t ops[256];
  if (cls) {
    int64_t ms = jc_reflect_getDeclaredMethods(cls); int32_t n = mgmt_alen(ms);
    for (int32_t i = 0; i < n && no < 256; i++) {
      int64_t m = mgmt_aget(ms, i); if (!m || !method_public(m, 0)) continue;
      const char *nm = jc_member_name_c(m), *md = jc_member_desc_c(m); if (!nm || !md) continue;
      if (!strcmp(nm, "getClass") || !strcmp(nm, "toString") || !strcmp(nm, "hashCode") || !strcmp(nm, "equals")) continue;
      int argc = jc_reflect_member_param_count(m); const char *p = strchr(md, ')'); char ret = p ? p[1] : 'V';
      int kind = 0, alen = 0;
      if (!argc && ret != 'V' && !strncmp(nm, "get", 3) && nm[3]) { kind = 1; alen = (int)strlen(nm + 3); }
      else if (!argc && ret == 'Z' && !strncmp(nm, "is", 2) && nm[2]) { kind = 2; alen = (int)strlen(nm + 2); }
      else if (argc == 1 && !strncmp(nm, "set", 3) && nm[3]) { kind = 3; alen = (int)strlen(nm + 3); }
      if (kind) {
        const char *an = nm + (kind == 1 ? 3 : kind == 2 ? 2 : 3); int32_t idx = -1;
        for (int32_t k = 0; k < na; k++) if ((int)strlen(attrs[k].name) == alen && !strncmp(attrs[k].name, an, (size_t)alen)) { idx = k; break; }
        if (idx < 0 && na < 128) { idx = na++; attrs[idx].name = mgmt_dup(an); attrs[idx].g = attrs[idx].s = 0; attrs[idx].is = 0; }
        if (idx >= 0) { if (kind == 1 || kind == 2) { attrs[idx].g = m; if (kind == 2) attrs[idx].is = 1; } else attrs[idx].s = m; }
      } else ops[no++] = m;
    }
  }
  int64_t aa = mgmt_array("[Ljavax/management/MBeanAttributeInfo;", na);
  for (int32_t i = 0; i < na; i++) {
    int64_t o = mgmt_obj("javax/management/MBeanAttributeInfo"), t = 0;
    if (attrs[i].g) t = member_ret_type(attrs[i].g);
    else if (attrs[i].s) { const char *d = jc_member_desc_c(attrs[i].s), *p = strchr(d, '('); if (p) { p++; char tmp[512]; desc_next(&p, tmp, sizeof tmp); t = type_from_str(tmp); } }
    jc_jmx_attrinfo_init(o, mgmt_str(attrs[i].name), t ? t : mgmt_str("java.lang.Object"), mgmt_str(""), attrs[i].g != 0, attrs[i].s != 0, attrs[i].is);
    mgmt_aset(aa, i, o);
  }
  int64_t oa = mgmt_array("[Ljavax/management/MBeanOperationInfo;", no);
  for (int32_t i = 0; i < no; i++) { int64_t o = mgmt_obj("javax/management/MBeanOperationInfo"); jc_jmx_opinfo_init_method(o, mgmt_str(""), ops[i]); mgmt_aset(oa, i, o); }
  return mi_new(mgmt_str(cname), mgmt_str(""), aa, mgmt_array("[Ljavax/management/MBeanConstructorInfo;", 0), oa, mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0), 0);
}

typedef struct { int64_t impl, iface; int32_t is_mx; } jmx_std;
static jmx_std *std_of(int64_t s) { if (!s) jc_throw_null(); return (jmx_std *)mgmt_state(s); }
void jc_jmx_stdmbean_init_mx(int64_t s, int64_t impl, int64_t iface, int32_t mx) {
  if (!s || !impl || !iface) jc_throw_null(); jmx_std *st = (jmx_std *)mgmt_salloc(s, sizeof(jmx_std)); st->impl = impl; st->iface = iface; st->is_mx = mx;
}
void jc_jmx_stdmbean_init(int64_t s, int64_t impl, int64_t iface) { jc_jmx_stdmbean_init_mx(s, impl, iface, 0); }
void jc_jmx_stdmbean_setImpl(int64_t s, int64_t impl) { if (!impl) jc_throw_null(); std_of(s)->impl = impl; }
int64_t jc_jmx_stdmbean_getImpl(int64_t s) { return std_of(s)->impl; }
int64_t jc_jmx_stdmbean_getIface(int64_t s) { return std_of(s)->iface; }
int64_t jc_jmx_stdmbean_getImplClass(int64_t s) { jmx_std *st = std_of(s); return st->impl ? (int64_t)(intptr_t)jc_class_of(st->impl) : 0; }
static int64_t std_impl_method(int64_t impl, int64_t iface_m, const char *name, const char *desc, int32_t argc) {
  int64_t cls = (int64_t)(intptr_t)jc_class_of(impl);
  if (iface_m) { int64_t m = find_method_walk(cls, jc_member_name_c(iface_m), jc_member_desc_c(iface_m), -1, 1); if (m) return m; }
  return find_method_walk(cls, name, desc, argc, 1);
}
int64_t jc_jmx_stdmbean_getAttribute(int64_t s, int64_t attr) {
  jmx_std *st = std_of(s); const char *an = mgmt_utf8(attr);
  int64_t gm = getter_for(st->iface, an, NULL); if (!gm) { mgmt_throw_attr_not_found(an); return 0; }
  int64_t im = std_impl_method(st->impl, gm, jc_member_name_c(gm), jc_member_desc_c(gm), 0);
  if (!im) { mgmt_throw("javax/management/ReflectionException", "no implementation"); return 0; }
  return invoke_noargs(im, st->impl);
}
void jc_jmx_stdmbean_setAttribute(int64_t s, int64_t attr) {
  jmx_std *st = std_of(s); const char *an = mgmt_utf8(jc_jmx_attribute_getName(attr));
  int64_t sm = setter_for(st->iface, an); if (!sm) { mgmt_throw_attr_not_found(an); return; }
  int64_t im = std_impl_method(st->impl, sm, jc_member_name_c(sm), jc_member_desc_c(sm), 1);
  if (!im) { mgmt_throw("javax/management/ReflectionException", "no implementation"); return; }
  int64_t args = mgmt_array("[Ljava/lang/Object;", 1); mgmt_aset(args, 0, jc_jmx_attribute_getValue(attr));
  (void)jc_reflect_method_invoke(im, st->impl, args);
}
int64_t jc_jmx_stdmbean_getAttributes(int64_t s, int64_t names) {
  jmx_std *st = std_of(s); int64_t out = mgmt_obj("javax/management/AttributeList"); if (out) jc_list_init(out);
  int32_t n = mgmt_alen(names);
  for (int32_t i = 0; i < n; i++) {
    int64_t nm = mgmt_aget(names, i); if (!nm) continue; const char *an = mgmt_utf8(nm);
    int64_t gm = getter_for(st->iface, an, NULL); if (!gm) continue;
    int64_t im = std_impl_method(st->impl, gm, jc_member_name_c(gm), jc_member_desc_c(gm), 0); if (!im) continue;
    int64_t a = mgmt_obj("javax/management/Attribute"); jc_jmx_attribute_init(a, nm, invoke_noargs(im, st->impl)); if (out) jc_list_add(out, a);
  }
  return out;
}
int64_t jc_jmx_stdmbean_setAttributes(int64_t s, int64_t attrs) {
  jmx_std *st = std_of(s); int64_t out = mgmt_obj("javax/management/AttributeList"); if (out) jc_list_init(out);
  if (!attrs) return out; jc_list *l = (jc_list *)(intptr_t)attrs;
  for (int32_t i = 0; i < l->size; i++) {
    int64_t a = l->elems[i]; if (!a) continue; const char *an = mgmt_utf8(jc_jmx_attribute_getName(a));
    int64_t sm = setter_for(st->iface, an); if (!sm) continue;
    int64_t im = std_impl_method(st->impl, sm, jc_member_name_c(sm), jc_member_desc_c(sm), 1); if (!im) continue;
    int64_t args = mgmt_array("[Ljava/lang/Object;", 1); mgmt_aset(args, 0, jc_jmx_attribute_getValue(a));
    (void)jc_reflect_method_invoke(im, st->impl, args); if (out) jc_list_add(out, a);
  }
  return out;
}
int64_t jc_jmx_stdmbean_invoke(int64_t s, int64_t op, int64_t args, int64_t sig) {
  (void)sig; jmx_std *st = std_of(s); const char *name = mgmt_utf8(op); if (!name) jc_throw_null();
  int argc = mgmt_alen(args); int64_t iface_m = 0;
  if (st->iface) {
    int64_t ms = jc_reflect_getDeclaredMethods(st->iface); int32_t n = mgmt_alen(ms);
    for (int32_t i = 0; i < n; i++) { int64_t m = mgmt_aget(ms, i); if (m && !strcmp(jc_member_name_c(m), name) && jc_reflect_member_param_count(m) == argc) { iface_m = m; break; } }
  }
  int64_t im = iface_m ? std_impl_method(st->impl, iface_m, name, NULL, argc) : find_method_walk((int64_t)(intptr_t)jc_class_of(st->impl), name, NULL, argc, 1);
  if (!im) { mgmt_throw_no_operation(name); return 0; }
  return jc_reflect_method_invoke(im, st->impl, args);
}
int64_t jc_jmx_stdmbean_getMBeanInfo(int64_t s) {
  jmx_std *st = std_of(s); char *cn = mgmt_utf8(mgmt_class_str(st->impl));
  return build_info_from_class(st->iface ? st->iface : (int64_t)(intptr_t)jc_class_of(st->impl), cn ? cn : "");
}
int64_t jc_jmx_mbeanreg_preRegister(int64_t self, int64_t server, int64_t name);
void jc_jmx_mbeanreg_postRegister(int64_t self, int64_t ok);
void jc_jmx_mbeanreg_preDeregister(int64_t self);
void jc_jmx_mbeanreg_postDeregister(int64_t self);
int64_t jc_jmx_mbeanreg_preRegister(int64_t self, int64_t server, int64_t name) {
  if (!self) return name; const char *cn = mgmt_class_c(self);
  if (!strcmp(cn, "javax/management/StandardMBean")) { int64_t impl = jc_jmx_stdmbean_getImpl(self); return impl ? jc_jmx_mbeanreg_preRegister(impl, server, name) : name; }
  jc_class *iface = jc_class_for_name("javax/management/MBeanRegistration"); if (!iface) return name;
  void *fn = jc_itab_lookup_opt(jc_class_of(self), iface, "preRegister", "(Ljavax/management/MBeanServer;Ljavax/management/ObjectName;)Ljavax/management/ObjectName;");
  if (!fn) return name; int64_t r = ((int64_t (*)(int64_t, int64_t, int64_t))fn)(self, server, name); return r ? r : name;
}
static void reg_cb(int64_t self, const char *name, const char *desc, int64_t arg) {
  if (!self) return; const char *cn = mgmt_class_c(self);
  if (!strcmp(cn, "javax/management/StandardMBean")) {
    int64_t impl = jc_jmx_stdmbean_getImpl(self);
    if (impl) { if (!strcmp(name, "postRegister")) jc_jmx_mbeanreg_postRegister(impl, arg); else if (!strcmp(name, "preDeregister")) jc_jmx_mbeanreg_preDeregister(impl); else jc_jmx_mbeanreg_postDeregister(impl); }
    return;
  }
  jc_class *iface = jc_class_for_name("javax/management/MBeanRegistration"); if (!iface) return;
  void *fn = jc_itab_lookup_opt(jc_class_of(self), iface, name, desc); if (!fn) return;
  if (arg == -1) ((void (*)(int64_t))fn)(self); else ((void (*)(int64_t, int64_t))fn)(self, arg);
}
void jc_jmx_mbeanreg_postRegister(int64_t self, int64_t ok) { reg_cb(self, "postRegister", "(Ljava/lang/Boolean;)V", ok); }
void jc_jmx_mbeanreg_preDeregister(int64_t self) { reg_cb(self, "preDeregister", "()V", -1); }
void jc_jmx_mbeanreg_postDeregister(int64_t self) { reg_cb(self, "postDeregister", "()V", -1); }

/* Platform MXBeans */
static int64_t g_singletons[6], g_pools[3], g_gc, g_hotspot, g_platform_server, g_start_ms, g_start_ns;
static int32_t g_mem_verbose, g_cl_verbose, g_cont_enabled, g_cpu_enabled = 1;
static int64_t g_peak_pool[3], g_uth[3], g_cth[3], g_utc[3], g_ctc[3];
static int64_t g_coll_used[3], g_mgmt_notif_seq, g_last_gc_info, g_gc_id;
static int32_t g_usage_exceeded[3], g_coll_valid[3], g_in_notify_check;
static mgmt_bean_state *bstate(int64_t o) { return o ? (mgmt_bean_state *)mgmt_state(o) : NULL; }
static int64_t bean_new(const char *cls, int32_t kind, int32_t idx) {
  int64_t o = mgmt_obj(cls); if (!o) return 0; mgmt_bean_state *s = (mgmt_bean_state *)mgmt_salloc(o, sizeof(mgmt_bean_state)); s->kind = kind; s->index = idx; return o;
}
static int64_t uptime_ms(void) {
  jc_system_currentTimeMillis(); if (!g_start_ms) { g_start_ms = jc_system_currentTimeMillis(); g_start_ns = jc_system_nanoTime(); return 0; }
  int64_t d = jc_system_nanoTime() - g_start_ns; return d > 0 ? d / 1000000LL : 0;
}
static void heap_nums(int64_t *init, int64_t *used, int64_t *comm, int64_t *max) {
  int64_t iface = jc_heap_initial_bytes();
  int64_t heap = jc_heap_total_bytes();
  int64_t freeb = jc_heap_free_bytes();
  if (freeb > heap) freeb = heap;
  if (iface > heap) iface = heap;
  if (iface < 0) iface = 0;
  *init = iface; *used = heap - freeb; *comm = heap; *max = jc_heap_max_bytes();
}
static int64_t make_usage(int64_t init, int64_t used, int64_t comm, int64_t max);
static int64_t pool_usage_obj(int32_t idx) {
  if (idx == 2) {
    int64_t used = jc_method_area_used_bytes();
    int64_t comm = used < 64 * 1024 ? 64 * 1024 : used;
    return make_usage(0, used, comm, -1);
  }
  int64_t a, b, c, d; heap_nums(&a, &b, &c, &d); int64_t half = c / 2, u = idx == 0 ? b / 2 : b - b / 2;
  return make_usage(0, u, half, d);
}
static int64_t bean_singleton(int32_t kind) {
  if (kind < 0 || kind > 5) return 0; if (g_singletons[kind]) return g_singletons[kind];
  const char *cls = kind == MGMT_RUNTIME ? "java/lang/management/RuntimeMXBean" : kind == MGMT_MEMORY ? "java/lang/management/MemoryMXBean" :
                    kind == MGMT_THREAD ? "java/lang/management/ThreadMXBean" : kind == MGMT_CLASSLOADING ? "java/lang/management/ClassLoadingMXBean" :
                    kind == MGMT_OS ? "java/lang/management/OperatingSystemMXBean" : "java/lang/management/CompilationMXBean";
  g_singletons[kind] = bean_new(cls, kind, 0); return g_singletons[kind];
}
int64_t jc_mgmt_mf_get(int32_t factory_id) {
  static const int32_t map[6] = {MGMT_CLASSLOADING, MGMT_MEMORY, MGMT_THREAD, MGMT_RUNTIME, MGMT_OS, MGMT_COMPILATION};
  return factory_id >= 0 && factory_id < 6 ? bean_singleton(map[factory_id]) : 0;
}
static int64_t pool_bean(int32_t i) { if (i < 0 || i > 2) return 0; if (!g_pools[i]) g_pools[i] = bean_new("java/lang/management/MemoryPoolMXBean", MGMT_POOL, i); return g_pools[i]; }
static int64_t gc_bean(void) { if (!g_gc) g_gc = bean_new("java/lang/management/GarbageCollectorMXBean", MGMT_GC, 0); return g_gc; }
static int64_t hotspot_bean(void) { if (!g_hotspot) g_hotspot = bean_new("com/sun/management/HotSpotDiagnosticMXBean", MGMT_HOTSPOT, 0); return g_hotspot; }
static int32_t platform_kind(int64_t o) {
  mgmt_bean_state *st = bstate(o); if (!st) return 0; const char *cn = mgmt_class_c(o);
  if (st->kind == MGMT_DELEGATE) return 1;
  return (!strncmp(cn, "java/lang/management/", 21) || !strncmp(cn, "com/sun/management/", 19)) && st->kind >= 0 && st->kind <= 20;
}
int64_t jc_mgmt_getObjectName(int64_t self) {
  mgmt_bean_state *st = bstate(self); if (!st) return 0; if (st->object_name) return st->object_name;
  char buf[256];
  switch (st->kind) {
    case MGMT_RUNTIME: snprintf(buf, sizeof buf, "java.lang:type=Runtime"); break;
    case MGMT_MEMORY: snprintf(buf, sizeof buf, "java.lang:type=Memory"); break;
    case MGMT_THREAD: snprintf(buf, sizeof buf, "java.lang:type=Threading"); break;
    case MGMT_CLASSLOADING: snprintf(buf, sizeof buf, "java.lang:type=ClassLoading"); break;
    case MGMT_OS: snprintf(buf, sizeof buf, "java.lang:type=OperatingSystem"); break;
    case MGMT_COMPILATION: snprintf(buf, sizeof buf, "java.lang:type=Compilation"); break;
    case MGMT_POOL: { const char *n[3] = {"Eden Space", "Tenured Gen", "Metaspace"}; snprintf(buf, sizeof buf, "java.lang:type=MemoryPool,name=%s", n[st->index >= 0 && st->index <= 2 ? st->index : 0]); break; }
    case MGMT_GC: snprintf(buf, sizeof buf, "java.lang:type=GarbageCollector,name=JC_GC"); break;
    case MGMT_MANAGER: snprintf(buf, sizeof buf, "java.lang:type=MemoryManager,name=JC_GC"); break;
    case MGMT_DELEGATE: snprintf(buf, sizeof buf, "JMImplementation:type=MBeanServerDelegate"); break;
    case MGMT_HOTSPOT: snprintf(buf, sizeof buf, "com.sun.management:type=HotSpotDiagnostic"); break;
    default: return 0;
  }
  st->object_name = on_from_text(buf, 0); return st->object_name;
}
int64_t jc_mgmt_runtime_pid(int64_t s) { (void)s; return MGMT_GETPID(); }
int64_t jc_mgmt_runtime_name(int64_t s) { (void)s; char b[128]; snprintf(b, sizeof b, "%ld@localhost", (long)MGMT_GETPID()); return mgmt_str(b); }
int64_t jc_mgmt_runtime_vmName(int64_t s) { (void)s; return mgmt_str("OpenJDK 64-Bit Server VM"); }
int64_t jc_mgmt_runtime_vmVendor(int64_t s) { (void)s; return mgmt_str("jc"); }
int64_t jc_mgmt_runtime_vmVersion(int64_t s) { (void)s; return mgmt_str("21.0.0"); }
int64_t jc_mgmt_runtime_specName(int64_t s) { (void)s; return mgmt_str("Java Platform API Specification"); }
int64_t jc_mgmt_runtime_specVendor(int64_t s) { (void)s; return mgmt_str("jc"); }
int64_t jc_mgmt_runtime_specVersion(int64_t s) { (void)s; return mgmt_str("21"); }
int64_t jc_mgmt_runtime_mgmtSpecVersion(int64_t s) { (void)s; return mgmt_str("2.0"); }
int64_t jc_mgmt_runtime_classPath(int64_t s) { (void)s; int64_t v = jc_system_getProperty(mgmt_str("java.class.path")); return v ? v : mgmt_str(""); }
int64_t jc_mgmt_runtime_libraryPath(int64_t s) { (void)s; int64_t v = jc_system_getProperty(mgmt_str("java.library.path")); return v ? v : mgmt_str(""); }
int32_t jc_mgmt_runtime_bootSupported(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_runtime_bootClassPath(int64_t s) { (void)s; mgmt_throw("java/lang/UnsupportedOperationException", "Boot class path not supported"); return 0; }
int64_t jc_mgmt_runtime_args(int64_t s) {
  (void)s;
  int64_t l = mgmt_list_new();
  int32_t n = jc_vm_option_count();
  for (int32_t i = 0; i < n; i++) {
    const char *o = jc_vm_option_at(i);
    if (o != NULL) jc_list_add(l, mgmt_str(o));
  }
  return l;
}
int64_t jc_mgmt_runtime_uptime(int64_t s) { (void)s; return uptime_ms(); }
int64_t jc_mgmt_runtime_startTime(int64_t s) { (void)s; return jc_system_currentTimeMillis() - uptime_ms(); }
int64_t jc_mgmt_runtime_props(int64_t s) { (void)s; return jc_system_getProperties(); }
typedef struct { int64_t init, used, comm, max; } mgmt_memusage;
void jc_mgmt_memusage_init(int64_t s, int64_t init, int64_t used, int64_t comm, int64_t max) {
  if (!s) jc_throw_null();
  char msg[160];
  if (init < -1) { snprintf(msg, sizeof msg, "init parameter = %lld is negative but not -1.", (long long)init); mgmt_throw("java/lang/IllegalArgumentException", msg); return; }
  if (max < -1) { snprintf(msg, sizeof msg, "max parameter = %lld is negative but not -1.", (long long)max); mgmt_throw("java/lang/IllegalArgumentException", msg); return; }
  if (used < 0) { snprintf(msg, sizeof msg, "used parameter = %lld is negative.", (long long)used); mgmt_throw("java/lang/IllegalArgumentException", msg); return; }
  if (comm < 0) { snprintf(msg, sizeof msg, "committed parameter = %lld is negative.", (long long)comm); mgmt_throw("java/lang/IllegalArgumentException", msg); return; }
  if (used > comm) { snprintf(msg, sizeof msg, "used = %lld should be <= committed = %lld", (long long)used, (long long)comm); mgmt_throw("java/lang/IllegalArgumentException", msg); return; }
  if (max >= 0 && comm > max) { snprintf(msg, sizeof msg, "committed = %lld should be < max = %lld", (long long)comm, (long long)max); mgmt_throw("java/lang/IllegalArgumentException", msg); return; }
  mgmt_memusage *m = (mgmt_memusage *)mgmt_salloc(s, sizeof(mgmt_memusage)); m->init = init; m->used = used; m->comm = comm; m->max = max;
}
static int64_t mu_kb(int64_t v) {
  if (v >= 0) return v / 1024;
  return -((-v + 1023) / 1024);
}
static void mu_assign(int64_t s, int64_t init, int64_t used, int64_t comm, int64_t max) {
  mgmt_memusage *m = (mgmt_memusage *)mgmt_salloc(s, sizeof(mgmt_memusage));
  m->init = init; m->used = used; m->comm = comm; m->max = max;
}
static mgmt_memusage *mu_of(int64_t s) { if (!s) jc_throw_null(); return (mgmt_memusage *)mgmt_state(s); }
int64_t jc_mgmt_memusage_getInit(int64_t s) { return mu_of(s)->init; }
int64_t jc_mgmt_memusage_getUsed(int64_t s) { return mu_of(s)->used; }
int64_t jc_mgmt_memusage_getCommitted(int64_t s) { return mu_of(s)->comm; }
int64_t jc_mgmt_memusage_getMax(int64_t s) { return mu_of(s)->max; }
int64_t jc_mgmt_memusage_toString(int64_t s) {
  mgmt_memusage *m = mu_of(s); char b[256];
  snprintf(b, sizeof b, "init = %lld(%lldK) used = %lld(%lldK) committed = %lld(%lldK) max = %lld(%lldK)",
           (long long)m->init, (long long)mu_kb(m->init), (long long)m->used, (long long)mu_kb(m->used),
           (long long)m->comm, (long long)mu_kb(m->comm), (long long)m->max, (long long)mu_kb(m->max));
  return mgmt_str(b);
}
static int64_t make_usage(int64_t init, int64_t used, int64_t comm, int64_t max) {
  int64_t o = mgmt_obj("java/lang/management/MemoryUsage"); if (o) jc_mgmt_memusage_init(o, init, used, comm, max); return o;
}
int64_t jc_mgmt_memusage_from(int64_t cd) {
  if (!cd) return 0;
  const char *cn = mgmt_class_c(cd);
  if (!strcmp(cn, "java/lang/management/MemoryUsage")) return cd;
  if (!om_cd_matches_ct(cd, om_usage_type())) {
    mgmt_throw("java/lang/IllegalArgumentException", "Unexpected composite type for MemoryUsage");
    return 0;
  }
  int64_t o = mgmt_obj("java/lang/management/MemoryUsage"); if (!o) return 0;
  int64_t a = om_cd_get_required(cd, "init"), b = om_cd_get_required(cd, "used");
  int64_t c = om_cd_get_required(cd, "committed"), d = om_cd_get_required(cd, "max");
  mu_assign(o, a ? jc_unbox(a) : 0, b ? jc_unbox(b) : 0, c ? jc_unbox(c) : 0, d ? jc_unbox(d) : 0);
  return o;
}
static int64_t g_usage_ct, g_mni_ct;
static int64_t om_make_ct(const char *type_name, const char *desc, int32_t n, const char **keys, const char **descs, int64_t *types) {
  int64_t o = mgmt_obj("javax/management/openmbean/CompositeType"); if (!o) return 0;
  mgmt_opentype *t = (mgmt_opentype *)mgmt_salloc(o, sizeof(mgmt_opentype));
  t->kind = 1; t->simple = -1; t->type_name = mgmt_str(type_name); t->desc = mgmt_str(desc);
  t->class_name = mgmt_str("javax.management.openmbean.CompositeData"); t->n = n;
  t->keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  t->key_descs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  t->types = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) {
    t->keys[i] = mgmt_str(keys[i]); t->key_descs[i] = mgmt_str(descs ? descs[i] : keys[i]);
    t->types[i] = types ? types[i] : om_simple_type(9);
  }
  for (int32_t i = 1; i < n; i++) {
    int64_t k = t->keys[i], d = t->key_descs[i], ty = t->types[i]; int32_t j = i - 1;
    while (j >= 0 && jc_str_compareTo(t->keys[j], k) > 0) {
      t->keys[j + 1] = t->keys[j]; t->key_descs[j + 1] = t->key_descs[j]; t->types[j + 1] = t->types[j]; j--;
    }
    t->keys[j + 1] = k; t->key_descs[j + 1] = d; t->types[j + 1] = ty;
  }
  return o;
}
static int64_t om_usage_type(void) {
  if (g_usage_ct) return g_usage_ct;
  static const char *keys[4] = {"init", "used", "committed", "max"};
  int64_t longt = om_simple_type(6);
  int64_t types[4] = {longt, longt, longt, longt};
  g_usage_ct = om_make_ct("java.lang.management.MemoryUsage", "MemoryUsage", 4, keys, keys, types);
  return g_usage_ct;
}
static int64_t om_mni_type(void) {
  if (g_mni_ct) return g_mni_ct;
  static const char *keys[3] = {"poolName", "usage", "count"};
  int64_t types[3] = {om_simple_type(9), om_usage_type(), om_simple_type(6)};
  g_mni_ct = om_make_ct("java.lang.management.MemoryNotificationInfo", "MemoryNotificationInfo", 3, keys, keys, types);
  return g_mni_ct;
}
static int64_t om_cd_for_usage(int64_t usage) {
  if (!usage) return 0;
  int64_t cd = mgmt_obj("javax/management/openmbean/CompositeDataSupport"); if (!cd) return 0;
  mgmt_cd *d = (mgmt_cd *)mgmt_salloc(cd, sizeof(mgmt_cd)); d->type = om_usage_type(); d->n = 4;
  d->keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * 4); d->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * 4);
  static const char *keys[4] = {"committed", "init", "max", "used"};
  int64_t vals[4] = {jc_mgmt_memusage_getCommitted(usage), jc_mgmt_memusage_getInit(usage),
                     jc_mgmt_memusage_getMax(usage), jc_mgmt_memusage_getUsed(usage)};
  for (int i = 0; i < 4; i++) { d->keys[i] = mgmt_str(keys[i]); d->vals[i] = mgmt_box_long(vals[i]); }
  return cd;
}
static int64_t om_cd_for_mni(int64_t pool, int64_t usage, int64_t count) {
  int64_t cd = mgmt_obj("javax/management/openmbean/CompositeDataSupport"); if (!cd) return 0;
  mgmt_cd *d = (mgmt_cd *)mgmt_salloc(cd, sizeof(mgmt_cd)); d->type = om_mni_type(); d->n = 3;
  d->keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * 3); d->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * 3);
  d->keys[0] = mgmt_str("count"); d->vals[0] = mgmt_box_long(count);
  d->keys[1] = mgmt_str("poolName"); d->vals[1] = pool;
  d->keys[2] = mgmt_str("usage"); d->vals[2] = om_cd_for_usage(usage);
  return cd;
}
typedef struct { int64_t pool, usage, count; } mgmt_mni;
static mgmt_mni *mni_of(int64_t s) { if (!s) jc_throw_null(); return (mgmt_mni *)mgmt_state(s); }
void jc_mgmt_mni_init(int64_t s, int64_t pool, int64_t usage, int64_t count) {
  if (!s || !pool || !usage) jc_throw_null();
  if (count < 0) { mgmt_throw("java/lang/IllegalArgumentException", "count is negative"); return; }
  mgmt_mni *m = (mgmt_mni *)mgmt_salloc(s, sizeof(mgmt_mni));
  m->pool = pool; m->usage = usage; m->count = count;
}
void jc_mgmt_mni_init_cd(int64_t s, int64_t cd) {
  if (!cd) { jc_throw_null_msg("Null CompositeData"); return; }
  if (!om_cd_matches_ct(cd, om_mni_type())) {
    mgmt_throw("java/lang/IllegalArgumentException", "Unexpected composite type for MemoryNotificationInfo");
    return;
  }
  int64_t pool = om_cd_get_required(cd, "poolName");
  int64_t usage = om_cd_get_required(cd, "usage");
  int64_t count = om_cd_get_required(cd, "count");
  if (usage && strcmp(mgmt_class_c(usage), "java/lang/management/MemoryUsage")) usage = jc_mgmt_memusage_from(usage);
  jc_mgmt_mni_init(s, pool, usage, count ? jc_unbox(count) : 0);
}
int64_t jc_mgmt_mni_from(int64_t cd) {
  if (!cd) return 0;
  int64_t o = mgmt_obj("java/lang/management/MemoryNotificationInfo"); if (o) jc_mgmt_mni_init_cd(o, cd); return o;
}
int64_t jc_mgmt_mni_pool(int64_t s) { return mni_of(s)->pool; }
int64_t jc_mgmt_mni_usage(int64_t s) { return mni_of(s)->usage; }
int64_t jc_mgmt_mni_count(int64_t s) { return mni_of(s)->count; }

typedef struct {
  int64_t id, start, end, duration, before, after, type;
} mgmt_gcinfo;
static mgmt_gcinfo *gcinfo_of(int64_t s) { if (!s) jc_throw_null(); return (mgmt_gcinfo *)mgmt_state(s); }
static int64_t om_gc_type(void) {
  static int64_t ct;
  if (ct) return ct;
  static const char *keys[6] = {"id", "startTime", "endTime", "duration", "memoryUsageBeforeGc", "memoryUsageAfterGc"};
  int64_t longt = om_simple_type(6);
  int64_t types[6] = {longt, longt, longt, longt, longt, longt};
  ct = om_make_ct("com.sun.management.GcInfo", "GcInfo", 6, keys, keys, types);
  return ct;
}
static int64_t gcinfo_new(int64_t id, int64_t start, int64_t end, int64_t duration, int64_t before, int64_t after) {
  int64_t o = mgmt_obj("com/sun/management/GcInfo"); if (!o) return 0;
  mgmt_gcinfo *g = (mgmt_gcinfo *)mgmt_salloc(o, sizeof(mgmt_gcinfo));
  g->id = id; g->start = start; g->end = end; g->duration = duration;
  g->before = before; g->after = after; g->type = om_gc_type();
  return o;
}
int64_t jc_mgmt_gcinfo_id(int64_t s) { return gcinfo_of(s)->id; }
int64_t jc_mgmt_gcinfo_start(int64_t s) { return gcinfo_of(s)->start; }
int64_t jc_mgmt_gcinfo_end(int64_t s) { return gcinfo_of(s)->end; }
int64_t jc_mgmt_gcinfo_duration(int64_t s) { return gcinfo_of(s)->duration; }
int64_t jc_mgmt_gcinfo_before(int64_t s) { return gcinfo_of(s)->before; }
int64_t jc_mgmt_gcinfo_after(int64_t s) { return gcinfo_of(s)->after; }
int64_t jc_mgmt_gcinfo_compositeType(int64_t s) { (void)s; return om_gc_type(); }
int32_t jc_mgmt_gcinfo_containsKey(int64_t s, int64_t key) {
  (void)s; if (!key) return 0; char *k = mgmt_utf8(key);
  return k && (!strcmp(k, "id") || !strcmp(k, "startTime") || !strcmp(k, "endTime") ||
              !strcmp(k, "duration") || !strcmp(k, "memoryUsageBeforeGc") || !strcmp(k, "memoryUsageAfterGc"));
}
int64_t jc_mgmt_gcinfo_get(int64_t s, int64_t key) {
  mgmt_gcinfo *g = gcinfo_of(s);
  if (!key) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument key cannot be a null or empty String.");
    return 0;
  }
  int64_t kt = jc_str_trim(key);
  if (jc_str_length(kt) == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Argument key cannot be a null or empty String.");
    return 0;
  }
  char *k = mgmt_utf8(kt);
  if (k && !strcmp(k, "id")) return mgmt_box_long(g->id);
  if (k && !strcmp(k, "startTime")) return mgmt_box_long(g->start);
  if (k && !strcmp(k, "endTime")) return mgmt_box_long(g->end);
  if (k && !strcmp(k, "duration")) return mgmt_box_long(g->duration);
  if (k && !strcmp(k, "memoryUsageBeforeGc")) return g->before;
  if (k && !strcmp(k, "memoryUsageAfterGc")) return g->after;
  char msg[256];
  snprintf(msg, sizeof msg, "Argument key=\"%s\" is not an existing item name for this CompositeData instance.", k ? k : "");
  mgmt_throw("javax/management/openmbean/InvalidKeyException", msg);
  return 0;
}
int64_t jc_mgmt_gcinfo_getAll(int64_t s, int64_t keys) {
  int32_t n = mgmt_alen(keys); int64_t out = mgmt_array("[Ljava/lang/Object;", n);
  for (int32_t i = 0; i < n; i++) mgmt_aset(out, i, jc_mgmt_gcinfo_get(s, mgmt_aget(keys, i)));
  return out;
}
int32_t jc_mgmt_gcinfo_containsValue(int64_t s, int64_t v) {
  mgmt_gcinfo *g = gcinfo_of(s);
  int64_t vals[6] = {mgmt_box_long(g->id), mgmt_box_long(g->start), mgmt_box_long(g->end),
                     mgmt_box_long(g->duration), g->before, g->after};
  for (int i = 0; i < 6; i++) if (jc_obj_equals(vals[i], v)) return 1;
  return 0;
}
int64_t jc_mgmt_gcinfo_values(int64_t s) {
  int64_t l = mgmt_list_new(); mgmt_gcinfo *g = gcinfo_of(s);
  jc_list_add(l, mgmt_box_long(g->id)); jc_list_add(l, mgmt_box_long(g->start));
  jc_list_add(l, mgmt_box_long(g->end)); jc_list_add(l, mgmt_box_long(g->duration));
  jc_list_add(l, g->before); jc_list_add(l, g->after); return l;
}
int32_t jc_mgmt_gcinfo_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0;
  if (strcmp(mgmt_class_c(a), "com/sun/management/GcInfo") || strcmp(mgmt_class_c(b), "com/sun/management/GcInfo")) return 0;
  mgmt_gcinfo *x = gcinfo_of(a), *y = gcinfo_of(b);
  return x->id == y->id && x->start == y->start && x->end == y->end && x->duration == y->duration;
}
int32_t jc_mgmt_gcinfo_hashCode(int64_t s) {
  mgmt_gcinfo *g = gcinfo_of(s);
  return (int32_t)g->id * 31 + (int32_t)g->start * 17 + (int32_t)g->end;
}
int64_t jc_mgmt_gcinfo_toString(int64_t s) {
  mgmt_gcinfo *g = gcinfo_of(s); int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, mgmt_str("GcInfo[id=")); jc_sb_append_long(sb, g->id);
  jc_sb_append_str(sb, mgmt_str(", duration=")); jc_sb_append_long(sb, g->duration);
  jc_sb_append_char(sb, ']'); return jc_sb_to_string(sb);
}
int64_t jc_mgmt_gcinfo_toCompositeData(int64_t s, int64_t ct) { (void)ct; return s; }
int64_t jc_mgmt_gcinfo_from(int64_t cd) {
  if (!cd) { jc_throw_null(); return 0; }
  int64_t id = om_cd_get_required(cd, "id"), start = om_cd_get_required(cd, "startTime");
  int64_t end = om_cd_get_required(cd, "endTime"), dur = om_cd_get_required(cd, "duration");
  int64_t before = om_cd_get_required(cd, "memoryUsageBeforeGc");
  int64_t after = om_cd_get_required(cd, "memoryUsageAfterGc");
  return gcinfo_new(id ? jc_unbox(id) : 0, start ? jc_unbox(start) : 0, end ? jc_unbox(end) : 0,
                    dur ? jc_unbox(dur) : 0, before, after);
}
int64_t jc_mgmt_gc_lastInfo(int64_t s) { (void)s; return g_last_gc_info; }

static int64_t pool_used_now(int32_t idx, int64_t *comm_out) {
  if (idx == 2) { if (comm_out) *comm_out = 2 * 1024 * 1024; return 1024 * 1024; }
  int64_t a, b, c, d; heap_nums(&a, &b, &c, &d);
  if (comm_out) *comm_out = c / 2;
  return idx == 0 ? b / 2 : b - b / 2;
}
static void emit_mgmt_notification(int64_t sender, int64_t source, const char *type, int64_t user_data, const char *msg) {
  int64_t n = mgmt_obj("javax/management/Notification"); if (!n) return;
  int64_t seq = ++g_mgmt_notif_seq;
  jc_jmx_notif_init_seq_msg(n, mgmt_str(type), source, seq, jc_system_currentTimeMillis(), msg ? mgmt_str(msg) : 0);
  jc_jmx_notif_setUserData(n, user_data);
  jc_jmx_nbs_send(sender, n);
}
static void check_memory_notifications(int after_gc) {
  if (g_in_notify_check) return;
  int any = 0;
  for (int i = 0; i < 3; i++) if (g_uth[i] > 0 || (after_gc && g_cth[i] > 0)) any = 1;
  if (!any) return;
  g_in_notify_check = 1;
  int64_t mem = bean_singleton(MGMT_MEMORY);
  static const char *names[3] = {"Eden Space", "Tenured Gen", "Metaspace"};
  if (mem) for (int i = 0; i < 3; i++) {
    int64_t comm = 0, used = pool_used_now(i, &comm);
    if (g_uth[i] > 0) {
      int exceeded = used >= g_uth[i];
      if (exceeded && !g_usage_exceeded[i]) {
        g_usage_exceeded[i] = 1; g_utc[i]++;
        int64_t usage = make_usage(0, used, comm, -1);
        int64_t user = om_cd_for_mni(mgmt_str(names[i]), usage, g_utc[i]);
        int64_t source = jc_mgmt_getObjectName(pool_bean(i));
        emit_mgmt_notification(mem, source, "java.management.memory.threshold.exceeded", user, "Memory usage threshold exceeded");
      } else if (!exceeded) g_usage_exceeded[i] = 0;
    }
    if (after_gc && g_cth[i] > 0) {
      int64_t cused = g_coll_valid[i] ? g_coll_used[i] : used;
      if (cused >= g_cth[i]) {
        g_ctc[i]++;
        int64_t usage = make_usage(0, cused, comm, -1);
        int64_t user = om_cd_for_mni(mgmt_str(names[i]), usage, g_ctc[i]);
        int64_t source = jc_mgmt_getObjectName(pool_bean(i));
        emit_mgmt_notification(mem, source, "java.management.memory.collection.threshold.exceeded", user, "Memory collection usage threshold exceeded");
      }
    }
  }
  g_in_notify_check = 0;
}
static void jc_mgmt_check_usage_notifications(void) { check_memory_notifications(0); }
static int64_t gc_usage_map(void) {
  int64_t m = mgmt_map_new(); static const char *names[3] = {"Eden Space", "Tenured Gen", "Metaspace"};
  for (int i = 0; i < 3; i++) {
    int64_t comm = 0, used = pool_used_now(i, &comm);
    int64_t u = make_usage(0, used, comm, -1);
    jc_map_put(m, mgmt_str(names[i]), u);
  }
  return m;
}
void jc_mgmt_on_gc(void) {
  int64_t comm = 0;
  for (int i = 0; i < 3; i++) { g_coll_used[i] = pool_used_now(i, &comm); g_coll_valid[i] = 1; }
  check_memory_notifications(1);
  if (g_gc) {
    int64_t now = jc_system_currentTimeMillis();
    int64_t before = gc_usage_map(), after = gc_usage_map();
    int64_t info = gcinfo_new(++g_gc_id, now, now, 0, before, after);
    g_last_gc_info = info;
    int64_t source = jc_mgmt_getObjectName(g_gc);
    emit_mgmt_notification(g_gc, source, "com.sun.management.gc.notification", info, "Garbage collection");
  }
}

int32_t jc_mgmt_memory_pendingFinal(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_memory_heap(int64_t s) { (void)s; jc_mgmt_check_usage_notifications(); int64_t a, b, c, d; heap_nums(&a, &b, &c, &d); return make_usage(a, b, c, d); }
int64_t jc_mgmt_memory_nonheap(int64_t s) { (void)s; return make_usage(0, 1024 * 1024, 2 * 1024 * 1024, -1); }
int32_t jc_mgmt_memory_isVerbose(int64_t s) { (void)s; return g_mem_verbose; }
void jc_mgmt_memory_setVerbose(int64_t s, int32_t v) { (void)s; g_mem_verbose = v != 0; }
void jc_mgmt_memory_gc(int64_t s) { (void)s; jc_system_gc(); }
int64_t jc_mgmt_pool_name(int64_t s) { mgmt_bean_state *st = bstate(s); const char *n[3] = {"Eden Space", "Tenured Gen", "Metaspace"}; int i = st && st->index >= 0 && st->index <= 2 ? st->index : 0; return mgmt_str(n[i]); }
int64_t jc_mgmt_pool_type(int64_t s) { mgmt_bean_state *st = bstate(s); return jc_mgmt_memory_type(st && st->index == 2 ? 1 : 0); }
int64_t jc_mgmt_pool_usage(int64_t s) {
  jc_mgmt_check_usage_notifications();
  mgmt_bean_state *st = bstate(s); int i = st && st->index >= 0 && st->index <= 2 ? st->index : 0;
  int64_t u = pool_usage_obj(i); if (u) { int64_t x = jc_mgmt_memusage_getUsed(u); if (x > g_peak_pool[i]) g_peak_pool[i] = x; } return u;
}
int64_t jc_mgmt_pool_peakUsage(int64_t s) { mgmt_bean_state *st = bstate(s); int i = st && st->index >= 0 && st->index <= 2 ? st->index : 0; return g_peak_pool[i] ? make_usage(0, g_peak_pool[i], g_peak_pool[i], -1) : jc_mgmt_pool_usage(s); }
void jc_mgmt_pool_resetPeak(int64_t s) { mgmt_bean_state *st = bstate(s); int i = st && st->index >= 0 && st->index <= 2 ? st->index : 0; int64_t u = pool_usage_obj(i); g_peak_pool[i] = u ? jc_mgmt_memusage_getUsed(u) : 0; }
int32_t jc_mgmt_pool_valid(int64_t s) { (void)s; return 1; }
int64_t jc_mgmt_pool_managerNames(int64_t s) { (void)s; int64_t a = mgmt_array("[Ljava/lang/String;", 1); mgmt_aset(a, 0, mgmt_str("JC_GC")); return a; }
int64_t jc_mgmt_pool_usageThreshold(int64_t s) { mgmt_bean_state *st = bstate(s); return st && st->index >= 0 && st->index <= 2 ? g_uth[st->index] : 0; }
void jc_mgmt_pool_setUsageThreshold(int64_t s, int64_t v) { if (v < 0) { mgmt_throw("java/lang/IllegalArgumentException", "negative"); return; } mgmt_bean_state *st = bstate(s); if (st && st->index >= 0 && st->index <= 2) { g_uth[st->index] = v; g_usage_exceeded[st->index] = 0; } }
int32_t jc_mgmt_pool_usageExceeded(int64_t s) { int64_t t = jc_mgmt_pool_usageThreshold(s); if (t <= 0) return 0; int64_t u = jc_mgmt_pool_usage(s); return u && jc_mgmt_memusage_getUsed(u) >= t; }
int64_t jc_mgmt_pool_usageThresholdCount(int64_t s) { mgmt_bean_state *st = bstate(s); return st && st->index >= 0 && st->index <= 2 ? g_utc[st->index] : 0; }
int32_t jc_mgmt_pool_usageThresholdSupported(int64_t s) { (void)s; return 1; }
int64_t jc_mgmt_pool_collThreshold(int64_t s) { mgmt_bean_state *st = bstate(s); return st && st->index >= 0 && st->index <= 2 ? g_cth[st->index] : 0; }
void jc_mgmt_pool_setCollThreshold(int64_t s, int64_t v) { if (v < 0) { mgmt_throw("java/lang/IllegalArgumentException", "negative"); return; } mgmt_bean_state *st = bstate(s); if (st && st->index >= 0 && st->index <= 2) g_cth[st->index] = v; }
int32_t jc_mgmt_pool_collExceeded(int64_t s) { int64_t t = jc_mgmt_pool_collThreshold(s); if (t <= 0) return 0; int64_t u = jc_mgmt_pool_collectionUsage(s); return u && jc_mgmt_memusage_getUsed(u) >= t; }
int64_t jc_mgmt_pool_collThresholdCount(int64_t s) { mgmt_bean_state *st = bstate(s); return st && st->index >= 0 && st->index <= 2 ? g_ctc[st->index] : 0; }
int64_t jc_mgmt_pool_collectionUsage(int64_t s) {
  mgmt_bean_state *st = bstate(s); int i = st && st->index >= 0 && st->index <= 2 ? st->index : 0;
  if (!g_coll_valid[i]) return jc_mgmt_pool_usage(s);
  int64_t comm = 0, used = g_coll_used[i], max = -1;
  if (i == 2) comm = 2 * 1024 * 1024;
  else { int64_t a, b, c, d; heap_nums(&a, &b, &c, &d); comm = c / 2; max = d; }
  return make_usage(0, used, comm, max);
}
int32_t jc_mgmt_pool_collThresholdSupported(int64_t s) { (void)s; return 1; }
int64_t jc_mgmt_manager_name(int64_t s) { (void)s; return mgmt_str("JC_GC"); }
int32_t jc_mgmt_manager_valid(int64_t s) { (void)s; return 1; }
int64_t jc_mgmt_manager_poolNames(int64_t s) { (void)s; int64_t a = mgmt_array("[Ljava/lang/String;", 3); mgmt_aset(a, 0, mgmt_str("Eden Space")); mgmt_aset(a, 1, mgmt_str("Tenured Gen")); mgmt_aset(a, 2, mgmt_str("Metaspace")); return a; }
int64_t jc_mgmt_gc_count(int64_t s) { (void)s;
#ifndef JC_NO_GC
  return (int64_t)GC_get_gc_no();
#else
  return 0;
#endif
}
int64_t jc_mgmt_gc_time(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_comp_name(int64_t s) { (void)s; return mgmt_str("jc"); }
int32_t jc_mgmt_comp_supported(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_comp_time(int64_t s) { (void)s; mgmt_throw("java/lang/UnsupportedOperationException", "not supported"); return 0; }
int64_t jc_mgmt_cl_totalLoaded(int64_t s) { (void)s; return jc_total_loaded_class_count(); }
int32_t jc_mgmt_cl_loaded(int64_t s) { (void)s; return jc_loaded_class_count(); }
int64_t jc_mgmt_cl_unloaded(int64_t s) { (void)s; return jc_unloaded_class_count(); }
int32_t jc_mgmt_cl_isVerbose(int64_t s) { (void)s; return g_cl_verbose; }
void jc_mgmt_cl_setVerbose(int64_t s, int32_t v) { (void)s; g_cl_verbose = v != 0; }
int64_t jc_mgmt_os_name(int64_t s) { (void)s; int64_t v = jc_system_getProperty(mgmt_str("os.name")); return v ? v : mgmt_str("Linux"); }
int64_t jc_mgmt_os_arch(int64_t s) { (void)s; int64_t v = jc_system_getProperty(mgmt_str("os.arch")); return v ? v : mgmt_str("amd64"); }
int64_t jc_mgmt_os_version(int64_t s) { (void)s; return mgmt_str("1.0"); }
int32_t jc_mgmt_os_cpus(int64_t s) { (void)s;
#ifndef _WIN32
  long n = sysconf(_SC_NPROCESSORS_ONLN); if (n > 0) return (int32_t)n;
#endif
  return 4;
}
int64_t jc_mgmt_os_loadAverage(int64_t s) {
  (void)s; double v = -1.0;
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
  double l[1]; if (getloadavg(l, 1) == 1) v = l[0];
#endif
  return mgmt_double_bits(v);
}
int64_t jc_mgmt_os_committed(int64_t s) { (void)s; return -1; }
int64_t jc_mgmt_os_totalSwap(int64_t s) { (void)s; return -1; }
int64_t jc_mgmt_os_freeSwap(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_os_processCpu(int64_t s) { (void)s; return uptime_ms() * 1000000LL; }
int64_t jc_mgmt_os_freeMemory(int64_t s) { (void)s; int64_t a, b, c, d; heap_nums(&a, &b, &c, &d); return c > b ? c - b : 0; }
int64_t jc_mgmt_os_totalMemory(int64_t s) { (void)s; int64_t a, b, c, d; heap_nums(&a, &b, &c, &d); return d > 0 ? d : c; }
int64_t jc_mgmt_os_cpuLoad(int64_t s) { (void)s; return mgmt_double_bits(-1.0); }
typedef struct { int64_t name, value; int32_t origin; } mgmt_vmopt;
static mgmt_vmopt *vmopt_of(int64_t s) { return s ? (mgmt_vmopt *)mgmt_state(s) : NULL; }
static int32_t hotspot_known_option(const char *name, char *val, size_t cap) {
  if (jc_vm_diag_option(name, val, cap)) return 1;
  return 0;
}
static int64_t vmopt_new(const char *name, const char *value) {
  int64_t o = mgmt_obj("com/sun/management/VMOption");
  if (!o) return 0;
  mgmt_vmopt *opt = (mgmt_vmopt *)mgmt_salloc(o, sizeof(mgmt_vmopt));
  opt->name = mgmt_str(name);
  opt->value = mgmt_str(value);
  opt->origin = 0;
  return o;
}
int64_t jc_mgmt_hotspot_options(int64_t s) {
  (void)s;
  int64_t l = mgmt_list_new();
  static const char *names[] = {"MaxHeapSize", "InitialHeapSize", "UseCompressedOops", "UseCompressedClassPointers",
    "PrintGC", "PrintGCDetails", "PrintGCTimeStamps", "PrintGCDateStamps",
    "HeapDumpOnOutOfMemoryError", "HeapDumpPath", "CrashOnOutOfMemoryError",
    "OnOutOfMemoryError", "ErrorFile"};
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
    char val[64];
    if (hotspot_known_option(names[i], val, sizeof val)) jc_list_add(l, vmopt_new(names[i], val));
  }
  return l;
}
int64_t jc_mgmt_hotspot_option(int64_t s, int64_t n) {
  (void)s;
  if (!n) jc_throw_null();
  char *name = mgmt_utf8(n);
  char val[64];
  if (!name || !hotspot_known_option(name, val, sizeof val)) {
    char msg[512];
    snprintf(msg, sizeof msg, "Could not find option %s", name ? name : "null");
    mgmt_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  return vmopt_new(name, val);
}
void jc_mgmt_hotspot_setOption(int64_t s, int64_t n, int64_t v) {
  (void)s;
  if (!n || !v) jc_throw_null();
  char *name = mgmt_utf8(n), val[64];
  if (!name || !hotspot_known_option(name, val, sizeof val)) {
    char msg[512];
    snprintf(msg, sizeof msg, "Could not find option %s", name ? name : "null");
    mgmt_throw("java/lang/IllegalArgumentException", msg);
    return;
  }
  mgmt_throw("java/lang/IllegalArgumentException", "not writeable");
}
void jc_mgmt_hotspot_dumpHeap(int64_t s, int64_t p, int32_t l) {
  (void)s;
  if (!p) { jc_throw_null(); return; }
  char *path = mgmt_utf8(p);
  if (path == NULL || path[0] == 0) {
    mgmt_throw("java/lang/IllegalArgumentException", "Heap dump file name is empty");
    return;
  }
  size_t n = strlen(path);
  if (n < 6 || strcmp(path + n - 6, ".hprof") != 0) {
    mgmt_throw("java/lang/IllegalArgumentException",
               "heap dump file must have .hprof extension");
    return;
  }
  char err[512];
  err[0] = 0;
  if (!jc_diag_heap_dump(path, l != 0, NULL, err, sizeof err)) {
    mgmt_throw("java/io/IOException", err[0] ? err : "heap dump failed");
    return;
  }
}
int64_t jc_mgmt_vmopt_name(int64_t s) { mgmt_vmopt *o = vmopt_of(s); return o ? o->name : mgmt_str(""); }
int64_t jc_mgmt_vmopt_value(int64_t s) { mgmt_vmopt *o = vmopt_of(s); return o ? o->value : mgmt_str(""); }
int64_t jc_mgmt_vmopt_origin(int64_t s) { mgmt_vmopt *o = vmopt_of(s); return o ? o->origin : 0; }
int32_t jc_mgmt_vmopt_writeable(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_vmopt_toString(int64_t s) {
  mgmt_vmopt *o = vmopt_of(s);
  if (!o) return mgmt_str("");
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, o->name);
  jc_sb_append_char(sb, '=');
  jc_sb_append_str(sb, o->value);
  return jc_sb_to_string(sb);
}

/* ThreadMXBean/ThreadInfo */
typedef struct {
  int64_t id, name; int32_t state; int64_t bt, bc, wt, wc, lock_info, lock_name, lock_oid, lock_oname, stack;
  int32_t suspended, native, daemon, priority;
} mgmt_ti;
static int64_t stack_trace_now(void) { return jc_current_stack_trace(); }
static int64_t ti_new_depth(int64_t id, int32_t depth) {
  int64_t name = 0; int32_t st = 0, daemon = 0, prio = 5;
  if (!jc_mgmt_thread_snapshot(id, &name, &st, &daemon, &prio)) return 0;
  int64_t o = mgmt_obj("java/lang/management/ThreadInfo"); if (!o) return 0;
  mgmt_ti *t = (mgmt_ti *)mgmt_salloc(o, sizeof(mgmt_ti));
  t->id = id; t->name = name ? name : mgmt_str("Thread"); t->state = st; t->daemon = daemon; t->priority = prio; t->lock_oid = -1;
  int64_t stack = id == jc_mgmt_current_thread_id() ? stack_trace_now() : jc_mgmt_thread_stack_trace(id);
  if (!stack) stack = mgmt_array("[Ljava/lang/StackTraceElement;", 0);
  if (depth == 0) stack = mgmt_array("[Ljava/lang/StackTraceElement;", 0);
  else if (depth > 0 && mgmt_alen(stack) > depth) {
    int64_t trimmed = mgmt_array("[Ljava/lang/StackTraceElement;", depth);
    for (int32_t i = 0; i < depth; i++) mgmt_aset(trimmed, i, mgmt_aget(stack, i));
    stack = trimmed;
  }
  t->stack = stack;
  return o;
}
static int64_t ti_new(int64_t id) { return ti_new_depth(id, -1); }
static mgmt_ti *ti_of(int64_t s) { if (!s) jc_throw_null(); return (mgmt_ti *)mgmt_state(s); }
int32_t jc_mgmt_bean_threadCount(int64_t s) { (void)s; return jc_mgmt_thread_count(); }
int32_t jc_mgmt_bean_threadPeak(int64_t s) { (void)s; return jc_mgmt_peak_threads(); }
int64_t jc_mgmt_bean_threadTotal(int64_t s) { (void)s; return jc_mgmt_total_started_threads(); }
int32_t jc_mgmt_bean_threadDaemon(int64_t s) { (void)s; return jc_mgmt_daemon_thread_count(); }
int64_t jc_mgmt_bean_threadAllIds(int64_t s) {
  (void)s; int32_t n = jc_mgmt_thread_count(); int64_t *ids = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  n = jc_mgmt_thread_ids(ids, n); int64_t a = mgmt_array("[J", n); for (int32_t i = 0; i < n; i++) mgmt_aset(a, i, ids[i]); return a;
}
void jc_mgmt_bean_threadResetPeak(int64_t s) { (void)s; jc_mgmt_reset_peak_threads(); }
int64_t jc_mgmt_thread_info_1(int64_t s, int64_t id, int32_t depth) { (void)s; return ti_new_depth(id, depth); }
int64_t jc_mgmt_thread_info_arr(int64_t s, int64_t ids, int32_t depth) {
  (void)s; int32_t n = mgmt_alen(ids); int64_t a = mgmt_array("[Ljava/lang/management/ThreadInfo;", n);
  for (int32_t i = 0; i < n; i++) mgmt_aset(a, i, ti_new_depth(mgmt_aget(ids, i), depth)); return a;
}
int64_t jc_mgmt_thread_info_arr_dump(int64_t s, int64_t ids, int32_t a1, int32_t a2, int32_t d) { (void)a1; (void)a2; return jc_mgmt_thread_info_arr(s, ids, d); }
int64_t jc_mgmt_thread_dumpAll(int64_t s, int32_t a1, int32_t a2, int32_t d) {
  (void)s; (void)a1; (void)a2; (void)d; int32_t n = jc_mgmt_thread_count(); int64_t *ids = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  n = jc_mgmt_thread_ids(ids, n); int64_t a = mgmt_array("[Ljava/lang/management/ThreadInfo;", n);
  for (int32_t i = 0; i < n; i++) mgmt_aset(a, i, ti_new_depth(ids[i], d)); return a;
}
int32_t jc_mgmt_thread_contSupported(int64_t s) { (void)s; return 1; }
int32_t jc_mgmt_thread_contEnabled(int64_t s) { (void)s; return g_cont_enabled; }
void jc_mgmt_thread_setCont(int64_t s, int32_t v) { (void)s; g_cont_enabled = v != 0; }
int64_t jc_mgmt_thread_curCpuTime(int64_t s) { (void)s; return g_cpu_enabled ? jc_mgmt_current_thread_cpu_ns() : -1; }
int64_t jc_mgmt_thread_curUserTime(int64_t s) { return jc_mgmt_thread_curCpuTime(s); }
static int32_t texists(int64_t id) { int64_t n = 0; return jc_mgmt_thread_snapshot(id, &n, NULL, NULL, NULL); }
int64_t jc_mgmt_thread_cpuTime(int64_t s, int64_t id) { (void)s; return (!g_cpu_enabled || !texists(id)) ? -1 : jc_mgmt_current_thread_cpu_ns(); }
int64_t jc_mgmt_thread_userTime(int64_t s, int64_t id) { return jc_mgmt_thread_cpuTime(s, id); }
int32_t jc_mgmt_thread_cpuSupported(int64_t s) { (void)s; return 1; }
int32_t jc_mgmt_thread_cpuEnabled(int64_t s) { (void)s; return g_cpu_enabled; }
void jc_mgmt_thread_setCpu(int64_t s, int32_t v) { (void)s; g_cpu_enabled = v != 0; }
int64_t jc_mgmt_thread_deadlocked(int64_t s) { (void)s; return 0; }
int32_t jc_mgmt_thread_false(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_thread_zero(int64_t s) { (void)s; return 0; }
int64_t jc_mgmt_thread_zero_id(int64_t s, int64_t id) { (void)s; (void)id; return 0; }
int64_t jc_mgmt_thread_zero_arr(int64_t s, int64_t ids) { (void)s; return mgmt_array("[J", mgmt_alen(ids)); }
int64_t jc_mgmt_thread_cpuTime_arr(int64_t s, int64_t ids) {
  int32_t n = mgmt_alen(ids); int64_t a = mgmt_array("[J", n); for (int32_t i = 0; i < n; i++) mgmt_aset(a, i, jc_mgmt_thread_cpuTime(s, mgmt_aget(ids, i))); return a;
}
int64_t jc_mgmt_thread_userTime_arr(int64_t s, int64_t ids) { return jc_mgmt_thread_cpuTime_arr(s, ids); }
int64_t jc_mgmt_ti_getThreadId(int64_t s) { return ti_of(s)->id; }
int64_t jc_mgmt_ti_getThreadName(int64_t s) { return ti_of(s)->name; }
int64_t jc_mgmt_ti_getThreadState(int64_t s) { return jc_mgmt_thread_state(ti_of(s)->state); }
int64_t jc_mgmt_ti_getBlockedTime(int64_t s) { return ti_of(s)->bt; }
int64_t jc_mgmt_ti_getBlockedCount(int64_t s) { return ti_of(s)->bc; }
int64_t jc_mgmt_ti_getWaitedTime(int64_t s) { return ti_of(s)->wt; }
int64_t jc_mgmt_ti_getWaitedCount(int64_t s) { return ti_of(s)->wc; }
int64_t jc_mgmt_ti_getLockInfo(int64_t s) { return ti_of(s)->lock_info; }
int64_t jc_mgmt_ti_getLockName(int64_t s) { return ti_of(s)->lock_name; }
int64_t jc_mgmt_ti_getLockOwnerId(int64_t s) { return ti_of(s)->lock_oid; }
int64_t jc_mgmt_ti_getLockOwnerName(int64_t s) { return ti_of(s)->lock_oname; }
int64_t jc_mgmt_ti_getStackTrace(int64_t s) { return ti_of(s)->stack; }
int32_t jc_mgmt_ti_isSuspended(int64_t s) { return ti_of(s)->suspended; }
int32_t jc_mgmt_ti_isInNative(int64_t s) { return ti_of(s)->native; }
int32_t jc_mgmt_ti_isDaemon(int64_t s) { return ti_of(s)->daemon; }
int32_t jc_mgmt_ti_getPriority(int64_t s) { return ti_of(s)->priority; }
int64_t jc_mgmt_ti_toString(int64_t s) {
  mgmt_ti *t = ti_of(s); int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str("\""));
  jc_sb_append_str(sb, t->name); jc_sb_append_str(sb, mgmt_str("\" Id=")); jc_sb_append_long(sb, t->id);
  static const char *snames[] = {"NEW", "RUNNABLE", "BLOCKED", "WAITING", "TIMED_WAITING", "TERMINATED"};
  const char *sn = t->state >= 0 && t->state < 6 ? snames[t->state] : "RUNNABLE";
  jc_sb_append_char(sb, ' '); jc_sb_append_str(sb, mgmt_str(sn));
  if (t->daemon) jc_sb_append_str(sb, mgmt_str(" daemon"));
  jc_sb_append_str(sb, mgmt_str(" prio=")); jc_sb_append_int(sb, t->priority);
  if (t->stack) {
    int64_t stack = t->stack;
    int32_t n = 0;
    int64_t raw = stack;
    if (raw) n = jc_arraylength(raw);
    for (int32_t i = 0; i < n; i++) {
      int64_t e = jc_array_get(raw, i);
      if (!e) continue;
      jc_sb_append_char(sb, '\n');
      jc_sb_append_str(sb, mgmt_str("\tat "));
      jc_sb_append_str(sb, jc_ste_toString(e));
    }
  }
  return jc_sb_to_string(sb);
}
int64_t jc_mgmt_ti_emptyMonitors(int64_t s) { (void)s; return mgmt_array("[Ljava/lang/management/MonitorInfo;", 0); }
int64_t jc_mgmt_ti_emptyLocks(int64_t s) { (void)s; return mgmt_array("[Ljava/lang/management/LockInfo;", 0); }
static int64_t cd_opt(int64_t cd, const char *key) {
  int64_t k = mgmt_str(key);
  if (!cd || !om_cd_contains(cd, k)) return 0;
  return jc_mgmt_cd_get(cd, k);
}
int64_t jc_mgmt_ti_from(int64_t cd) {
  if (!cd) { jc_throw_null(); return 0; }
  int64_t o = mgmt_obj("java/lang/management/ThreadInfo"); if (!o) return 0;
  mgmt_ti *t = (mgmt_ti *)mgmt_salloc(o, sizeof(mgmt_ti));
  int64_t v = cd_opt(cd, "threadId"); t->id = v ? jc_unbox(v) : 0;
  v = cd_opt(cd, "threadName"); t->name = v ? v : mgmt_str("Thread");
  v = cd_opt(cd, "threadState");
  if (v) {
    const char *vn = mgmt_class_c(v);
    if (!strcmp(vn, "java/lang/Thread$State")) t->state = (int32_t)jc_enum_ordinal(v);
    else t->state = (int32_t)jc_mgmt_thread_state_valueOf(v) ? (int32_t)jc_enum_ordinal(jc_mgmt_thread_state_valueOf(v)) : 0;
  }
  v = cd_opt(cd, "blockedTime"); t->bt = v ? jc_unbox(v) : 0;
  v = cd_opt(cd, "blockedCount"); t->bc = v ? jc_unbox(v) : 0;
  v = cd_opt(cd, "waitedTime"); t->wt = v ? jc_unbox(v) : 0;
  v = cd_opt(cd, "waitedCount"); t->wc = v ? jc_unbox(v) : 0;
  v = cd_opt(cd, "lockName"); t->lock_name = v;
  v = cd_opt(cd, "lockOwnerId"); t->lock_oid = v ? jc_unbox(v) : -1;
  v = cd_opt(cd, "lockOwnerName"); t->lock_oname = v;
  v = cd_opt(cd, "lockInfo");
  if (v) {
    const char *vn = mgmt_class_c(v);
    if (!strcmp(vn, "java/lang/management/LockInfo") || !strcmp(vn, "java/lang/management/MonitorInfo")) t->lock_info = v;
    else if (strstr(vn, "CompositeData")) t->lock_info = jc_mgmt_lock_from(v);
  }
  v = cd_opt(cd, "isSuspended"); t->suspended = v ? (int32_t)jc_unbox(v) : 0;
  v = cd_opt(cd, "isInNative"); t->native = v ? (int32_t)jc_unbox(v) : 0;
  v = cd_opt(cd, "isDaemon"); t->daemon = v ? (int32_t)jc_unbox(v) : 0;
  v = cd_opt(cd, "priority"); t->priority = v ? (int32_t)jc_unbox(v) : 5;
  t->stack = mgmt_array("[Ljava/lang/StackTraceElement;", 0);
  return o;
}
typedef struct { int64_t cls; int32_t hash, depth; int64_t frame; } mgmt_lock;
static mgmt_lock *lock_of(int64_t s) { if (!s) jc_throw_null(); return (mgmt_lock *)mgmt_state(s); }
void jc_mgmt_lock_init(int64_t s, int64_t cls, int32_t hash) {
  if (!s) jc_throw_null();
  if (!cls) { mgmt_throw("java/lang/NullPointerException", "Parameter className cannot be null"); return; }
  mgmt_lock *l = (mgmt_lock *)mgmt_salloc(s, sizeof(mgmt_lock)); l->cls = cls; l->hash = hash; l->depth = -1;
}
void jc_mgmt_monitor_init(int64_t s, int64_t cls, int32_t hash, int32_t depth, int64_t frame) {
  if (!s) jc_throw_null();
  mgmt_lock *l = (mgmt_lock *)mgmt_salloc(s, sizeof(mgmt_lock)); l->cls = cls ? cls : mgmt_str(""); l->hash = hash; l->depth = depth; l->frame = frame;
}
int64_t jc_mgmt_lock_className(int64_t s) { return lock_of(s)->cls; }
int32_t jc_mgmt_lock_identityHashCode(int64_t s) { return lock_of(s)->hash; }
int32_t jc_mgmt_monitor_depth(int64_t s) { return lock_of(s)->depth; }
int64_t jc_mgmt_monitor_frame(int64_t s) { return lock_of(s)->frame; }
int64_t jc_mgmt_lock_toString(int64_t s) {
  mgmt_lock *l = lock_of(s); if (!l) return mgmt_str("");
  int64_t cls = l->cls ? l->cls : mgmt_str("");
  int64_t sb = jc_sb_new(); jc_sb_append_str(sb, cls); jc_sb_append_char(sb, '@');
  char h[32]; snprintf(h, sizeof h, "%x", (unsigned)l->hash); jc_sb_append_str(sb, mgmt_str(h));
  return jc_sb_to_string(sb);
}
static int64_t om_lock_type(void) {
  static int64_t ct;
  if (ct) return ct;
  static const char *keys[2] = {"className", "identityHashCode"};
  int64_t types[2] = {om_simple_type(9), om_simple_type(5)};
  ct = om_make_ct("java.lang.management.LockInfo", "LockInfo", 2, keys, keys, types);
  return ct;
}
int64_t jc_mgmt_lock_from(int64_t cd) {
  if (!cd) return 0;
  if (!om_cd_matches_ct(cd, om_lock_type())) {
    mgmt_throw("java/lang/IllegalArgumentException", "Unexpected composite type for LockInfo");
    return 0;
  }
  int64_t o = mgmt_obj("java/lang/management/LockInfo"); if (!o) return 0;
  int64_t cls = om_cd_get_required(cd, "className"), hash = om_cd_get_required(cd, "identityHashCode");
  jc_mgmt_lock_init(o, cls, hash ? (int32_t)jc_unbox(hash) : 0);
  return o;
}
int64_t jc_mgmt_monitor_from(int64_t cd) {
  if (!cd) return 0;
  int64_t o = mgmt_obj("java/lang/management/MonitorInfo"); if (!o) return 0;
  int64_t cls = cd_opt(cd, "className"), hash = cd_opt(cd, "identityHashCode");
  int64_t depth = cd_opt(cd, "lockedStackDepth"), frame = cd_opt(cd, "lockedStackFrame");
  jc_mgmt_monitor_init(o, cls, hash ? (int32_t)jc_unbox(hash) : 0, depth ? (int32_t)jc_unbox(depth) : -1, frame);
  return o;
}

/* Platform MXBean attributes / operations / metadata */
typedef struct { const char *n, *t; int32_t r, w; } aspec;
static const aspec a_rt[] = {{"Name","java.lang.String",1,0},{"VmName","java.lang.String",1,0},{"VmVendor","java.lang.String",1,0},{"VmVersion","java.lang.String",1,0},{"SpecName","java.lang.String",1,0},{"SpecVendor","java.lang.String",1,0},{"SpecVersion","java.lang.String",1,0},{"ManagementSpecVersion","java.lang.String",1,0},{"ClassPath","java.lang.String",1,0},{"LibraryPath","java.lang.String",1,0},{"BootClassPathSupported","boolean",1,0},{"BootClassPath","java.lang.String",1,0},{"InputArguments","java.util.List",1,0},{"Uptime","long",1,0},{"StartTime","long",1,0},{"SystemProperties","java.util.Map",1,0},{"Pid","long",1,0}};
static const aspec a_mem[] = {{"ObjectPendingFinalizationCount","int",1,0},{"HeapMemoryUsage","java.lang.management.MemoryUsage",1,0},{"NonHeapMemoryUsage","java.lang.management.MemoryUsage",1,0},{"Verbose","boolean",1,1}};
static const aspec a_thr[] = {{"ThreadCount","int",1,0},{"PeakThreadCount","int",1,0},{"TotalStartedThreadCount","long",1,0},{"DaemonThreadCount","int",1,0},{"AllThreadIds","[J",1,0},{"CurrentThreadCpuTime","long",1,0},{"CurrentThreadUserTime","long",1,0},{"ThreadContentionMonitoringSupported","boolean",1,0},{"ThreadContentionMonitoringEnabled","boolean",1,1},{"ThreadCpuTimeSupported","boolean",1,0},{"CurrentThreadCpuTimeSupported","boolean",1,0},{"ThreadCpuTimeEnabled","boolean",1,1},{"ObjectMonitorUsageSupported","boolean",1,0},{"SynchronizerUsageSupported","boolean",1,0}};
static const aspec a_cl[] = {{"TotalLoadedClassCount","long",1,0},{"LoadedClassCount","int",1,0},{"UnloadedClassCount","long",1,0},{"Verbose","boolean",1,1}};
static const aspec a_os[] = {{"Name","java.lang.String",1,0},{"Arch","java.lang.String",1,0},{"Version","java.lang.String",1,0},{"AvailableProcessors","int",1,0},{"SystemLoadAverage","double",1,0}};
static const aspec a_comp[] = {{"Name","java.lang.String",1,0},{"CompilationTimeMonitoringSupported","boolean",1,0},{"TotalCompilationTime","long",1,0}};
static const aspec a_pool[] = {{"Name","java.lang.String",1,0},{"Type","java.lang.management.MemoryType",1,0},{"Usage","java.lang.management.MemoryUsage",1,0},{"PeakUsage","java.lang.management.MemoryUsage",1,0},{"Valid","boolean",1,0},{"MemoryManagerNames","[Ljava.lang.String;",1,0},{"UsageThreshold","long",1,1},{"UsageThresholdExceeded","boolean",1,0},{"UsageThresholdCount","long",1,0},{"UsageThresholdSupported","boolean",1,0},{"CollectionUsageThreshold","long",1,1},{"CollectionUsageThresholdExceeded","boolean",1,0},{"CollectionUsageThresholdCount","long",1,0},{"CollectionUsage","java.lang.management.MemoryUsage",1,0},{"CollectionUsageThresholdSupported","boolean",1,0}};
static const aspec a_mgr[] = {{"Name","java.lang.String",1,0},{"Valid","boolean",1,0},{"MemoryPoolNames","[Ljava.lang.String;",1,0}};
static const aspec a_gc[] = {{"Name","java.lang.String",1,0},{"Valid","boolean",1,0},{"MemoryPoolNames","[Ljava.lang.String;",1,0},{"CollectionCount","long",1,0},{"CollectionTime","long",1,0}};
static const aspec a_del[] = {{"MBeanServerId","java.lang.String",1,0},{"SpecificationName","java.lang.String",1,0},{"SpecificationVersion","java.lang.String",1,0},{"SpecificationVendor","java.lang.String",1,0},{"ImplementationName","java.lang.String",1,0},{"ImplementationVersion","java.lang.String",1,0}};
static int32_t pattr_get(int64_t o, const char *a, int64_t *out) {
  mgmt_bean_state *st = bstate(o); if (!st || !a) return 0; *out = 0;
  switch (st->kind) {
    case MGMT_RUNTIME:
      if (!strcmp(a,"Name")) *out=jc_mgmt_runtime_name(o); else if (!strcmp(a,"VmName")) *out=jc_mgmt_runtime_vmName(o);
      else if (!strcmp(a,"VmVendor")) *out=jc_mgmt_runtime_vmVendor(o); else if (!strcmp(a,"VmVersion")) *out=jc_mgmt_runtime_vmVersion(o);
      else if (!strcmp(a,"SpecName")) *out=jc_mgmt_runtime_specName(o); else if (!strcmp(a,"SpecVendor")) *out=jc_mgmt_runtime_specVendor(o);
      else if (!strcmp(a,"SpecVersion")) *out=jc_mgmt_runtime_specVersion(o); else if (!strcmp(a,"ManagementSpecVersion")) *out=jc_mgmt_runtime_mgmtSpecVersion(o);
      else if (!strcmp(a,"ClassPath")) *out=jc_mgmt_runtime_classPath(o); else if (!strcmp(a,"LibraryPath")) *out=jc_mgmt_runtime_libraryPath(o);
      else if (!strcmp(a,"BootClassPathSupported")) *out=mgmt_box_bool(0); else if (!strcmp(a,"BootClassPath")) *out=mgmt_str("");
      else if (!strcmp(a,"InputArguments")) *out=jc_mgmt_runtime_args(o); else if (!strcmp(a,"Uptime")) *out=mgmt_box_long(jc_mgmt_runtime_uptime(o));
      else if (!strcmp(a,"StartTime")) *out=mgmt_box_long(jc_mgmt_runtime_startTime(o)); else if (!strcmp(a,"SystemProperties")) *out=jc_mgmt_runtime_props(o);
      else if (!strcmp(a,"Pid")) *out=mgmt_box_long(jc_mgmt_runtime_pid(o)); else return 0;
      return 1;
    case MGMT_MEMORY:
      if (!strcmp(a,"ObjectPendingFinalizationCount")) *out=mgmt_box_int(0); else if (!strcmp(a,"HeapMemoryUsage")) *out=jc_mgmt_memory_heap(o);
      else if (!strcmp(a,"NonHeapMemoryUsage")) *out=jc_mgmt_memory_nonheap(o); else if (!strcmp(a,"Verbose")) *out=mgmt_box_bool(g_mem_verbose); else return 0; return 1;
    case MGMT_THREAD:
      if (!strcmp(a,"ThreadCount")) *out=mgmt_box_int(jc_mgmt_thread_count()); else if (!strcmp(a,"PeakThreadCount")) *out=mgmt_box_int(jc_mgmt_peak_threads());
      else if (!strcmp(a,"TotalStartedThreadCount")) *out=mgmt_box_long(jc_mgmt_total_started_threads()); else if (!strcmp(a,"DaemonThreadCount")) *out=mgmt_box_int(jc_mgmt_daemon_thread_count());
      else if (!strcmp(a,"AllThreadIds")) *out=jc_mgmt_bean_threadAllIds(o); else if (!strcmp(a,"CurrentThreadCpuTime")) *out=mgmt_box_long(jc_mgmt_thread_curCpuTime(o));
      else if (!strcmp(a,"CurrentThreadUserTime")) *out=mgmt_box_long(jc_mgmt_thread_curUserTime(o)); else if (!strcmp(a,"ThreadContentionMonitoringSupported")) *out=mgmt_box_bool(1);
      else if (!strcmp(a,"ThreadContentionMonitoringEnabled")) *out=mgmt_box_bool(g_cont_enabled); else if (!strcmp(a,"ThreadCpuTimeSupported")) *out=mgmt_box_bool(1);
      else if (!strcmp(a,"CurrentThreadCpuTimeSupported")) *out=mgmt_box_bool(1); else if (!strcmp(a,"ThreadCpuTimeEnabled")) *out=mgmt_box_bool(g_cpu_enabled);
      else if (!strcmp(a,"ObjectMonitorUsageSupported")) *out=mgmt_box_bool(0); else if (!strcmp(a,"SynchronizerUsageSupported")) *out=mgmt_box_bool(0); else return 0; return 1;
    case MGMT_CLASSLOADING:
      if (!strcmp(a,"TotalLoadedClassCount")) *out=mgmt_box_long(jc_total_loaded_class_count()); else if (!strcmp(a,"LoadedClassCount")) *out=mgmt_box_int(jc_loaded_class_count());
      else if (!strcmp(a,"UnloadedClassCount")) *out=mgmt_box_long(jc_unloaded_class_count()); else if (!strcmp(a,"Verbose")) *out=mgmt_box_bool(g_cl_verbose); else return 0; return 1;
    case MGMT_OS:
      if (!strcmp(a,"Name")) *out=jc_mgmt_os_name(o); else if (!strcmp(a,"Arch")) *out=jc_mgmt_os_arch(o); else if (!strcmp(a,"Version")) *out=jc_mgmt_os_version(o);
      else if (!strcmp(a,"AvailableProcessors")) *out=mgmt_box_int(jc_mgmt_os_cpus(o)); else if (!strcmp(a,"SystemLoadAverage")) *out=mgmt_box_double(jc_mgmt_os_loadAverage(o)); else return 0; return 1;
    case MGMT_COMPILATION:
      if (!strcmp(a,"Name")) *out=jc_mgmt_comp_name(o); else if (!strcmp(a,"CompilationTimeMonitoringSupported")) *out=mgmt_box_bool(0);
      else if (!strcmp(a,"TotalCompilationTime")) *out=mgmt_box_long(0); else return 0; return 1;
    case MGMT_POOL:
      if (!strcmp(a,"Name")) *out=jc_mgmt_pool_name(o); else if (!strcmp(a,"Type")) *out=jc_mgmt_pool_type(o); else if (!strcmp(a,"Usage")) *out=jc_mgmt_pool_usage(o);
      else if (!strcmp(a,"PeakUsage")) *out=jc_mgmt_pool_peakUsage(o); else if (!strcmp(a,"Valid")) *out=mgmt_box_bool(1); else if (!strcmp(a,"MemoryManagerNames")) *out=jc_mgmt_pool_managerNames(o);
      else if (!strcmp(a,"UsageThreshold")) *out=mgmt_box_long(jc_mgmt_pool_usageThreshold(o)); else if (!strcmp(a,"UsageThresholdExceeded")) *out=mgmt_box_bool(jc_mgmt_pool_usageExceeded(o));
      else if (!strcmp(a,"UsageThresholdCount")) *out=mgmt_box_long(jc_mgmt_pool_usageThresholdCount(o)); else if (!strcmp(a,"UsageThresholdSupported")) *out=mgmt_box_bool(1);
      else if (!strcmp(a,"CollectionUsageThreshold")) *out=mgmt_box_long(jc_mgmt_pool_collThreshold(o)); else if (!strcmp(a,"CollectionUsageThresholdExceeded")) *out=mgmt_box_bool(0);
      else if (!strcmp(a,"CollectionUsageThresholdCount")) *out=mgmt_box_long(jc_mgmt_pool_collThresholdCount(o)); else if (!strcmp(a,"CollectionUsage")) *out=jc_mgmt_pool_collectionUsage(o);
      else if (!strcmp(a,"CollectionUsageThresholdSupported")) *out=mgmt_box_bool(1); else return 0; return 1;
    case MGMT_MANAGER:
      if (!strcmp(a,"Name")) *out=jc_mgmt_manager_name(o); else if (!strcmp(a,"Valid")) *out=mgmt_box_bool(1); else if (!strcmp(a,"MemoryPoolNames")) *out=jc_mgmt_manager_poolNames(o); else return 0; return 1;
    case MGMT_GC:
      if (!strcmp(a,"Name")) *out=jc_mgmt_manager_name(o); else if (!strcmp(a,"Valid")) *out=mgmt_box_bool(1); else if (!strcmp(a,"MemoryPoolNames")) *out=jc_mgmt_manager_poolNames(o);
      else if (!strcmp(a,"CollectionCount")) *out=mgmt_box_long(jc_mgmt_gc_count(o)); else if (!strcmp(a,"CollectionTime")) *out=mgmt_box_long(jc_mgmt_gc_time(o)); else return 0; return 1;
    case MGMT_DELEGATE:
      if (!strcmp(a,"MBeanServerId")) *out=mgmt_str("jc-mbean-server"); else if (!strcmp(a,"SpecificationName")) *out=mgmt_str("Java Management Extensions");
      else if (!strcmp(a,"SpecificationVersion")) *out=mgmt_str("1.4"); else if (!strcmp(a,"SpecificationVendor")) *out=mgmt_str("Oracle Corporation");
      else if (!strcmp(a,"ImplementationName")) *out=mgmt_str("jc"); else if (!strcmp(a,"ImplementationVersion")) *out=mgmt_str("1.0"); else return 0; return 1;
    default: return 0;
  }
}
static int32_t pattr_set(int64_t o, const char *a, int64_t v) {
  mgmt_bean_state *st = bstate(o); if (!st || !a) return 0; int64_t raw = v ? jc_unbox(v) : 0;
  if (st->kind == MGMT_MEMORY && !strcmp(a,"Verbose")) { g_mem_verbose = raw != 0; return 1; }
  if (st->kind == MGMT_CLASSLOADING && !strcmp(a,"Verbose")) { g_cl_verbose = raw != 0; return 1; }
  if (st->kind == MGMT_THREAD && !strcmp(a,"ThreadContentionMonitoringEnabled")) { g_cont_enabled = raw != 0; return 1; }
  if (st->kind == MGMT_THREAD && !strcmp(a,"ThreadCpuTimeEnabled")) { g_cpu_enabled = raw != 0; return 1; }
  if (st->kind == MGMT_POOL && st->index >= 0 && st->index <= 2) {
    if (!strcmp(a,"UsageThreshold")) { if (raw < 0) { mgmt_throw("java/lang/IllegalArgumentException","negative"); return 0; } g_uth[st->index] = raw; return 1; }
    if (!strcmp(a,"CollectionUsageThreshold")) { if (raw < 0) { mgmt_throw("java/lang/IllegalArgumentException","negative"); return 0; } g_cth[st->index] = raw; return 1; }
  }
  return 0;
}
static int64_t pinvoke(int64_t o, const char *op, int64_t args) {
  mgmt_bean_state *st = bstate(o); if (!st || !op) return 0;
  if (st->kind == MGMT_MEMORY && !strcmp(op,"gc")) { jc_system_gc(); return 0; }
  if (st->kind == MGMT_THREAD) {
    if (!strcmp(op,"resetPeakThreadCount")) { jc_mgmt_reset_peak_threads(); return 0; }
    if (!strcmp(op,"findDeadlockedThreads") || !strcmp(op,"findMonitorDeadlockedThreads")) return 0;
    if (!strcmp(op,"getThreadInfo") && mgmt_alen(args) >= 1) return ti_new(jc_unbox(mgmt_aget(args,0)));
    if (!strcmp(op,"getAllThreadIds")) return jc_mgmt_bean_threadAllIds(o);
    if (!strcmp(op,"dumpAllThreads")) return jc_mgmt_thread_dumpAll(o, 0, 0, -1);
  }
  if (st->kind == MGMT_HOTSPOT) {
    if (!strcmp(op,"dumpHeap") && mgmt_alen(args) >= 2) {
      int64_t p = mgmt_aget(args, 0);
      int64_t lv = mgmt_aget(args, 1);
      jc_mgmt_hotspot_dumpHeap(o, p, lv ? (int32_t)jc_unbox(lv) : 0);
      return 0;
    }
    if (!strcmp(op,"getVMOption") && mgmt_alen(args) >= 1)
      return jc_mgmt_hotspot_option(o, mgmt_aget(args, 0));
    if (!strcmp(op,"getDiagnosticOptions")) return jc_mgmt_hotspot_options(o);
    if (!strcmp(op,"setVMOption") && mgmt_alen(args) >= 2) {
      jc_mgmt_hotspot_setOption(o, mgmt_aget(args, 0), mgmt_aget(args, 1));
      return 0;
    }
  }
  mgmt_throw_no_operation(op); return 0;
}
static int64_t pinfo(int64_t o) {
  mgmt_bean_state *st = bstate(o); if (!st) return 0; const aspec *sp = a_mgr; int32_t n = 0;
  switch (st->kind) {
    case MGMT_RUNTIME: sp=a_rt; n=sizeof(a_rt)/sizeof(a_rt[0]); break; case MGMT_MEMORY: sp=a_mem; n=sizeof(a_mem)/sizeof(a_mem[0]); break;
    case MGMT_THREAD: sp=a_thr; n=sizeof(a_thr)/sizeof(a_thr[0]); break; case MGMT_CLASSLOADING: sp=a_cl; n=sizeof(a_cl)/sizeof(a_cl[0]); break;
    case MGMT_OS: sp=a_os; n=sizeof(a_os)/sizeof(a_os[0]); break; case MGMT_COMPILATION: sp=a_comp; n=sizeof(a_comp)/sizeof(a_comp[0]); break;
    case MGMT_POOL: sp=a_pool; n=sizeof(a_pool)/sizeof(a_pool[0]); break; case MGMT_MANAGER: sp=a_mgr; n=sizeof(a_mgr)/sizeof(a_mgr[0]); break;
    case MGMT_GC: sp=a_gc; n=sizeof(a_gc)/sizeof(a_gc[0]); break; case MGMT_DELEGATE: sp=a_del; n=sizeof(a_del)/sizeof(a_del[0]); break;
  }
  int64_t aa = mgmt_array("[Ljavax/management/MBeanAttributeInfo;", n);
  for (int32_t i = 0; i < n; i++) { int64_t x = mgmt_obj("javax/management/MBeanAttributeInfo"); jc_jmx_attrinfo_init(x, mgmt_str(sp[i].n), mgmt_str(sp[i].t), mgmt_str(""), sp[i].r, sp[i].w, 0); mgmt_aset(aa, i, x); }
  char *cn = mgmt_utf8(mgmt_class_str(o));
  int64_t notifs = (st->kind == MGMT_MEMORY || st->kind == MGMT_GC)
    ? jc_jmx_nbs_getInfo(o) : mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  return mi_new(mgmt_str(cn ? cn : ""), mgmt_str(""), aa, mgmt_array("[Ljavax/management/MBeanConstructorInfo;",0), mgmt_array("[Ljavax/management/MBeanOperationInfo;",0), notifs, 0);
}

/* Remote MBeanServerConnection wrapper and RMI notification callbacks. */
typedef struct jmx_remote_listener {
  int64_t listener, filter, handback, callback_obj;
  int32_t id;
  char *name;
  struct jmx_remote_listener *next;
} jmx_remote_listener;
typedef struct {
  int64_t target;
  int64_t owner;
  int32_t closed;
  int32_t next_id;
  jmx_remote_listener *listeners;
} jmx_remote_conn;
typedef struct {
  int64_t listener, filter, handback;
} jmx_remote_cb_state;

static int64_t mgmt_obj_call(int64_t obj, const char *iface, const char *name,
                             const char *desc, int nargs, const int64_t *args) {
  if (!obj) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  int64_t m = k ? jc_reflect_method_member(k, name, desc) : 0;
  if (!m && iface) {
    jc_class *ik = jc_class_for_name(iface);
    if (ik) m = jc_reflect_method_member(ik, name, desc);
  }
  if (!m) m = jc_proxy_method_for(obj, name, desc);
  if (!m) {
    char msg[512];
    snprintf(msg, sizeof msg, "method not found: %s%s", name ? name : "", desc ? desc : "");
    mgmt_throw("java/lang/UnsupportedOperationException", msg);
    return 0;
  }
  int64_t arr = mgmt_array("[Ljava/lang/Object;", nargs);
  for (int i = 0; i < nargs; i++) mgmt_aset(arr, i, args ? args[i] : 0);
  return jc_reflect_method_invoke(m, obj, arr);
}

static int32_t jmx_remote_is(int64_t s) {
  return s && !strcmp(mgmt_class_c(s), "jc/JmxRemoteConnection");
}
static int32_t jmx_local_mbs_is(int64_t s) {
  return s && !strcmp(mgmt_class_c(s), "jc/MBeanServerImpl");
}
static jmx_remote_conn *remote_of(int64_t s) {
  if (!s) jc_throw_null();
  jmx_remote_conn *r = (jmx_remote_conn *)mgmt_state(s);
  if (!r) mgmt_throw("java/io/IOException", "bad remote connection");
  return r;
}
static int64_t remote_call(jmx_remote_conn *r, const char *name, const char *desc, int64_t args) {
  if (!r || r->closed || !r->target) { mgmt_throw("java/io/IOException", "connection closed"); return 0; }
  return jc_rmi_proxy_call(r->target, "javax/management/remote/rmi/RMIConnection", name, desc, args);
}
static int64_t remote_new(int64_t target, int64_t owner) {
  int64_t o = mgmt_obj("jc/JmxRemoteConnection");
  if (!o) return 0;
  jmx_remote_conn *r = (jmx_remote_conn *)mgmt_salloc(o, sizeof(jmx_remote_conn));
  r->target = target;
  r->owner = owner;
  return o;
}
static int64_t remote_objname_text(int64_t on) {
  if (!on) return 0;
  if (!strcmp(mgmt_class_c(on), "javax/management/ObjectName")) return jc_jmx_objname_toString(on);
  return jc_obj_toString(on);
}
static int64_t remote_arg1(int64_t a) { return mgmt_array("[Ljava/lang/Object;", 0); }
static int32_t remote_query_apply(int64_t q, int64_t on) {
  if (!q) return 1;
  jc_class *qk = jc_class_of(q);
  if (!qk) return 1;
  if (!strcmp(qk->name, "javax/management/ObjectName")) return jc_jmx_objname_apply(q, on);
  jc_class *iface = jc_class_for_name("javax/management/QueryExp");
  void *fn = iface ? jc_itab_lookup_opt(qk, iface, "apply", "(Ljavax/management/ObjectName;)Z") : NULL;
  return fn ? ((int32_t (*)(int64_t, int64_t))fn)(q, on) : 1;
}
static int64_t remote_names_set(int64_t arr, int64_t q) {
  int64_t set = mgmt_set_new();
  int n = mgmt_alen(arr);
  for (int i = 0; i < n; i++) {
    char *t = mgmt_utf8(mgmt_aget(arr, i));
    int64_t on = t ? on_from_text(t, 0) : 0;
    if (on && remote_query_apply(q, on)) jc_set_add(set, on);
  }
  return set;
}
static int64_t remote_mbeans_set(int64_t arr, int64_t q) {
  int64_t set = mgmt_set_new();
  int n = mgmt_alen(arr);
  for (int i = 0; i + 1 < n; i += 2) {
    char *t = mgmt_utf8(mgmt_aget(arr, i));
    int64_t on = t ? on_from_text(t, 0) : 0;
    if (on && remote_query_apply(q, on))
      jc_set_add(set, oi_new(on, mgmt_aget(arr, i + 1)));
  }
  return set;
}
static int64_t remote_pair(int64_t obj) {
  int64_t a = mgmt_array("[Ljava/lang/String;", 2);
  mgmt_aset(a, 0, jc_jmx_objname_toString(jc_jmx_objectinstance_getObjectName(obj)));
  mgmt_aset(a, 1, jc_jmx_objectinstance_getClassName(obj));
  return a;
}
static int64_t remote_mbs_create(jmx_remote_conn *r, int64_t cls, int64_t name,
                                 int64_t args, int64_t sig) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 4);
  mgmt_aset(a, 0, cls); mgmt_aset(a, 1, remote_objname_text(name));
  mgmt_aset(a, 2, args); mgmt_aset(a, 3, sig);
  int64_t res = remote_call(r, "jcCreateMBean", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)[Ljava/lang/String;", a);
  if (!res) return 0;
  int64_t on = on_from_text(mgmt_utf8(mgmt_aget(res, 0)), 0);
  return oi_new(on, mgmt_aget(res, 1));
}
static int64_t remote_mbs_queryNames(jmx_remote_conn *r, int64_t pat, int64_t q) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 1);
  mgmt_aset(a, 0, remote_objname_text(pat));
  int64_t res = remote_call(r, "jcQueryNames", "(Ljava/lang/String;)[Ljava/lang/String;", a);
  return remote_names_set(res, q);
}
static int64_t remote_mbs_queryMBeans(jmx_remote_conn *r, int64_t pat, int64_t q) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 1);
  mgmt_aset(a, 0, remote_objname_text(pat));
  int64_t res = remote_call(r, "jcQueryMBeans", "(Ljava/lang/String;)[Ljava/lang/String;", a);
  return remote_mbeans_set(res, q);
}
static int64_t remote_mbs_getObjectInstance(jmx_remote_conn *r, int64_t name) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 1);
  mgmt_aset(a, 0, remote_objname_text(name));
  int64_t res = remote_call(r, "jcGetObjectInstance", "(Ljava/lang/String;)[Ljava/lang/String;", a);
  if (!res) return 0;
  int64_t on = on_from_text(mgmt_utf8(mgmt_aget(res, 0)), 0);
  return oi_new(on, mgmt_aget(res, 1));
}
static int64_t remote_mbs_getAttribute(jmx_remote_conn *r, int64_t name, int64_t attr) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 2);
  mgmt_aset(a, 0, remote_objname_text(name)); mgmt_aset(a, 1, attr);
  return remote_call(r, "jcGetAttribute", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;", a);
}
static int64_t remote_mbs_getAttributes(jmx_remote_conn *r, int64_t name, int64_t names) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 2);
  mgmt_aset(a, 0, remote_objname_text(name)); mgmt_aset(a, 1, names);
  int64_t res = remote_call(r, "jcGetAttributes", "(Ljava/lang/String;[Ljava/lang/String;)[Ljava/lang/Object;", a);
  int64_t out = mgmt_obj("javax/management/AttributeList");
  if (out) jc_list_init(out);
  int n = mgmt_alen(res);
  for (int i = 0; i + 1 < n && out; i += 2) {
    int64_t at = mgmt_obj("javax/management/Attribute");
    jc_jmx_attribute_init(at, mgmt_aget(res, i), mgmt_aget(res, i + 1));
    jc_list_add(out, at);
  }
  return out;
}
static void remote_mbs_setAttribute(jmx_remote_conn *r, int64_t name, int64_t attr) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 3);
  mgmt_aset(a, 0, remote_objname_text(name));
  mgmt_aset(a, 1, jc_jmx_attribute_getName(attr));
  mgmt_aset(a, 2, jc_jmx_attribute_getValue(attr));
  (void)remote_call(r, "jcSetAttribute", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;)V", a);
}
static int64_t remote_mbs_setAttributes(jmx_remote_conn *r, int64_t name, int64_t attrs) {
  int64_t out = mgmt_obj("javax/management/AttributeList");
  if (out) jc_list_init(out);
  if (!attrs) return out;
  jc_list *l = (jc_list *)(intptr_t)attrs;
  for (int32_t i = 0; i < l->size; i++) {
    int64_t at = l->elems[i];
    if (!at) continue;
    remote_mbs_setAttribute(r, name, at);
    if (out) jc_list_add(out, at);
  }
  return out;
}
static int64_t remote_mbs_invoke(jmx_remote_conn *r, int64_t name, int64_t op,
                                 int64_t args, int64_t sig) {
  int64_t a = mgmt_array("[Ljava/lang/Object;", 4);
  mgmt_aset(a, 0, remote_objname_text(name)); mgmt_aset(a, 1, op);
  mgmt_aset(a, 2, args); mgmt_aset(a, 3, sig);
  return remote_call(r, "jcInvoke", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", a);
}
static void remote_mbs_remove_listener_entry(jmx_remote_conn *r, jmx_remote_listener **prev) {
  jmx_remote_listener *e = *prev;
  *prev = e->next;
  int64_t a = mgmt_array("[Ljava/lang/Object;", 2);
  mgmt_aset(a, 0, mgmt_str(e->name ? e->name : ""));
  mgmt_aset(a, 1, mgmt_box_int(e->id));
  (void)remote_call(r, "jcRemoveNotificationListener", "(Ljava/lang/String;Ljava/lang/Integer;)V", a);
  if (e->callback_obj) jc_rmi_unexport(e->callback_obj, 1);
}
static void remote_mbs_add_listener(jmx_remote_conn *r, int64_t name, int64_t l, int64_t f, int64_t h) {
  if (!l) jc_throw_null();
  for (jmx_remote_listener *e = r->listeners; e; e = e->next)
    if (e->listener == l && e->filter == f && e->handback == h) return;
  int64_t cb = mgmt_obj("jc/JmxRemoteListenerImpl");
  jmx_remote_cb_state *cs = (jmx_remote_cb_state *)mgmt_salloc(cb, sizeof(jmx_remote_cb_state));
  cs->listener = l; cs->filter = f; cs->handback = h;
  int64_t port = 0, objid = 0;
  int64_t proxy = jc_rmi_jmx_export(cb, 0, "jc/JmxRemoteCallback", "127.0.0.1", &port, &objid);
  char *nt = mgmt_utf8(remote_objname_text(name));
  int64_t a = mgmt_array("[Ljava/lang/Object;", 2);
  mgmt_aset(a, 0, mgmt_str(nt ? nt : "")); mgmt_aset(a, 1, proxy);
  int64_t res = remote_call(r, "jcAddNotificationListener", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Integer;", a);
  jmx_remote_listener *e = (jmx_remote_listener *)GC_MALLOC(sizeof(jmx_remote_listener));
  memset(e, 0, sizeof *e);
  e->listener = l; e->filter = f; e->handback = h;
  e->callback_obj = cb; e->id = (int32_t)jc_unbox(res);
  e->name = nt ? mgmt_dup(nt) : mgmt_dup("");
  e->next = r->listeners; r->listeners = e;
}
static void remote_mbs_remove_listener(jmx_remote_conn *r, int64_t l, int32_t all,
                                       int64_t f, int64_t h) {
  jmx_remote_listener **pp = &r->listeners;
  int rem = 0;
  while (*pp) {
    jmx_remote_listener *e = *pp;
    int ok = all ? (e->listener == l && e->filter == f && e->handback == h) : (e->listener == l);
    if (ok) { remote_mbs_remove_listener_entry(r, pp); rem = 1; if (!all) return; }
    else pp = &e->next;
  }
  if (!rem) mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
}
static void remote_mbs_close(jmx_remote_conn *r) {
  if (!r || r->closed) return;
  while (r->listeners) remote_mbs_remove_listener_entry(r, &r->listeners);
  int64_t a = remote_arg1(0);
  (void)remote_call(r, "close", "()V", a);
  r->closed = 1;
}

static int64_t jmx_remote_callback_dispatch(int64_t self, const char *name, const char *desc, int64_t args) {
  (void)desc;
  if (strcmp(name, "jcHandleNotification") != 0) return 0;
  jmx_remote_cb_state *st = (jmx_remote_cb_state *)mgmt_state(self);
  if (!st) return 0;
  jc_array *a = (jc_array *)(intptr_t)args;
  int64_t *slots = a ? (int64_t *)a->data : NULL;
  char *type = slots && a->length > 0 && slots[0] ? mgmt_utf8(slots[0]) : NULL;
  char *src = slots && a->length > 1 && slots[1] ? mgmt_utf8(slots[1]) : NULL;
  int64_t seq = slots && a->length > 2 && slots[2] ? jc_unbox(slots[2]) : 0;
  int64_t tm = slots && a->length > 3 && slots[3] ? jc_unbox(slots[3]) : 0;
  char *msg = slots && a->length > 4 && slots[4] ? mgmt_utf8(slots[4]) : 0;
  int64_t data = slots && a->length > 5 ? slots[5] : 0;
  int64_t n = mgmt_obj("javax/management/Notification");
  if (!n) return 0;
  int64_t srcObj = (src && *src) ? on_from_text(src, 0) : 0;
  if (!srcObj) srcObj = mgmt_str(src ? src : "");
  jc_jmx_notif_init_seq_msg(n, mgmt_str(type ? type : ""), srcObj, seq, tm, msg ? mgmt_str(msg) : 0);
  if (data) jc_jmx_notif_setUserData(n, data);
  jmx_listener_entry e;
  memset(&e, 0, sizeof e);
  e.listener = st->listener; e.filter = st->filter; e.handback = st->handback;
  dispatch_listener(&e, n);
  return 0;
}

int64_t jc_jmx_remote_bridge_handle(int64_t self, int64_t notif, int64_t hb) {
  (void)hb;
  if (!self || !notif) return 0;
  int64_t *state = (int64_t *)mgmt_state(self);
  int64_t cb = state ? state[0] : 0;
  if (!cb) return 0;
  int64_t type = jc_jmx_notif_getType(notif);
  int64_t src = jc_jmx_event_getSource(notif);
  int64_t seq = jc_jmx_notif_getSeq(notif);
  int64_t tm = jc_jmx_notif_getTime(notif);
  int64_t msg = jc_jmx_notif_getMsg(notif);
  int64_t data = jc_jmx_notif_getUserData(notif);
  /* Remote notifications identify the emitting MBean by its ObjectName. */
  int64_t srcStr = state[1] ? state[1] : mgmt_str("");
  if (!state[1] && src) {
    if (!strcmp(mgmt_class_c(src), "javax/management/ObjectName")) srcStr = jc_jmx_objname_toString(src);
    else srcStr = jc_obj_toString(src);
  }
  int64_t dataWire = 0;
  if (data) {
    const char *dc = mgmt_class_c(data);
    if (!strcmp(dc, "java/lang/String") || !strncmp(dc, "java/lang/", 10)) dataWire = data;
    else dataWire = jc_obj_toString(data);
  }
  int64_t a = mgmt_array("[Ljava/lang/Object;", 6);
  mgmt_aset(a, 0, type ? type : mgmt_str(""));
  mgmt_aset(a, 1, srcStr);
  mgmt_aset(a, 2, mgmt_box_long(seq));
  mgmt_aset(a, 3, mgmt_box_long(tm));
  mgmt_aset(a, 4, msg);
  mgmt_aset(a, 5, dataWire);
  jc_rmi_proxy_call(cb, "jc/JmxRemoteCallback", "jcHandleNotification",
                    "(Ljava/lang/String;Ljava/lang/String;JJLjava/lang/String;Ljava/lang/Object;)V", a);
  return 0;
}

static int64_t ext_mbs_call(int64_t s, const char *name, const char *desc, int n, const int64_t *args) {
  return mgmt_obj_call(s, "javax/management/MBeanServerConnection", name, desc, n, args);
}

/* MBeanServer */
typedef struct jmx_entry { int64_t name, object, class_name; jmx_listener_entry *listeners; struct jmx_entry *next; } jmx_entry;
typedef struct jmx_mbserver { int32_t id, tracked; int64_t dom; jmx_entry *entries; struct jmx_mbserver *next; } jmx_mbserver;
static jmx_mbserver *g_mbservers;
static int32_t g_next_mbs = 1;
static int64_t g_all_servers[32]; static int32_t g_all_count;
static void remember_server(int64_t o) { for (int32_t i = 0; i < g_all_count; i++) if (g_all_servers[i] == o) return; if (g_all_count < 32) g_all_servers[g_all_count++] = o; }
static jmx_mbserver *mbs_of(int64_t s) { if (!s) jc_throw_null(); jmx_mbserver *m = (jmx_mbserver *)mgmt_state(s); if (!m) mgmt_throw("javax/management/RuntimeOperationsException", "bad MBeanServer"); return m; }
static jmx_entry *mbs_find(jmx_mbserver *m, int64_t name) { for (jmx_entry *e = m ? m->entries : NULL; e; e = e->next) if (jc_jmx_objname_equals(e->name, name)) return e; return NULL; }
static int64_t mbs_obj_class(int64_t obj) {
  const char *cn = mgmt_class_c(obj);
  if (!strcmp(cn, "javax/management/StandardMBean")) { int64_t im = jc_jmx_stdmbean_getImpl(obj); if (im) return mgmt_class_str(im); }
  jc_class *iface = jc_class_for_name("javax/management/DynamicMBean");
  if (iface && jc_instanceof(obj, iface)) { int64_t info = 0; if (dynamic_info(obj, &info) && info) { int64_t c = jc_jmx_mbeaninfo_getClassName(info); if (c) return c; } }
  return mgmt_class_str(obj);
}
static jmx_entry *mbs_add(jmx_mbserver *m, int64_t name, int64_t obj) {
  jmx_entry *e = (jmx_entry *)GC_MALLOC(sizeof(jmx_entry)); memset(e, 0, sizeof *e);
  e->name = name; e->object = obj; e->class_name = mbs_obj_class(obj);
  if (!m->entries) m->entries = e; else { jmx_entry *t = m->entries; while (t->next) t = t->next; t->next = e; }
  return e;
}
static int32_t is_dynamic(int64_t o) {
  if (!o) return 0; if (!strcmp(mgmt_class_c(o), "javax/management/StandardMBean")) return 1;
  jc_class *i = jc_class_for_name("javax/management/DynamicMBean"); return i && jc_instanceof(o, i);
}
static int64_t mbs_new(int64_t dom, int32_t tracked) {
  int64_t o = mgmt_obj("jc/MBeanServerImpl"); if (!o) return 0;
  jmx_mbserver *m = (jmx_mbserver *)mgmt_salloc(o, sizeof(jmx_mbserver));
  m->id = g_next_mbs++; m->tracked = tracked; m->dom = dom ? dom : mgmt_str("DefaultDomain"); remember_server(o);
  int64_t del = bean_new("javax/management/MBeanServerDelegate", MGMT_DELEGATE, m->id);
  if (del) { int64_t dn = on_from_text("JMImplementation:type=MBeanServerDelegate", 0); if (dn) mbs_add(m, dn, del); }
  if (tracked) { m->next = g_mbservers; g_mbservers = m; }
  return o;
}
static void mbs_forward(int64_t source, int64_t notif) {
  if (!source || !notif) return;
  for (int32_t i = 0; i < g_all_count; i++) {
    jmx_mbserver *m = (jmx_mbserver *)mgmt_state(g_all_servers[i]); if (!m) continue;
    for (jmx_entry *e = m->entries; e; e = e->next) if (e->object == source) for (jmx_listener_entry *l = e->listeners; l; l = l->next) dispatch_listener(l, notif);
  }
}
static void forward_notification(int64_t source, int64_t notif) { mbs_forward(source, notif); }
typedef struct { int64_t source; } jmx_bridge;
void jc_jmx_listener_handle(int64_t self, int64_t notif, int64_t hb) {
  (void)hb; jmx_bridge *b = (jmx_bridge *)mgmt_state(self); if (b) forward_notification(b->source, notif);
}
static int64_t mbs_register(int64_t self, int64_t obj, int64_t name) {
  jmx_mbserver *m = mbs_of(self); if (!obj || !name) jc_throw_null();
  if (mbs_find(m, name)) { char *ns = mgmt_utf8(jc_jmx_objname_toString(name)); mgmt_throw("javax/management/InstanceAlreadyExistsException", ns ? ns : "null"); return 0; }
  int64_t fn = jc_jmx_mbeanreg_preRegister(obj, self, name); if (!fn) fn = name;
  if (mbs_find(m, fn)) { char *ns = mgmt_utf8(jc_jmx_objname_toString(fn)); mgmt_throw("javax/management/InstanceAlreadyExistsException", ns ? ns : "null"); return 0; }
  mbs_add(m, fn, obj);
  jc_class *nb = jc_class_for_name("javax/management/NotificationBroadcaster");
  if (nb && jc_instanceof(obj, nb)) {
    jc_class *oi = jc_class_for_name("jc/JmxListener");
    if (oi) {
      void *add = jc_itab_lookup_opt(jc_class_of(obj), nb, "addNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V");
      if (add) {
        int64_t bridge = mgmt_obj("jc/JmxListener");
        if (bridge) { jmx_bridge *b = (jmx_bridge *)mgmt_salloc(bridge, sizeof(jmx_bridge)); b->source = obj; ((void (*)(int64_t,int64_t,int64_t,int64_t))add)(obj, bridge, 0, 0); }
      }
    }
  }
  jc_jmx_mbeanreg_postRegister(obj, mgmt_box_bool(1)); return oi_new(fn, mbs_obj_class(obj));
}
int64_t jc_jmx_mbs_register(int64_t s, int64_t obj, int64_t name) {
  if (s && !jmx_local_mbs_is(s)) {
    int64_t args[3] = {mgmt_box_int(0), obj, name};
    (void)args;
    return mgmt_obj_call(s, "javax/management/MBeanServer", "registerMBean",
                         "(Ljava/lang/Object;Ljavax/management/ObjectName;)Ljavax/management/ObjectInstance;", 2, (int64_t[]){obj, name});
  }
  return mbs_register(s, obj, name);
}
int64_t jc_jmx_mbs_create_args(int64_t s, int64_t cls, int64_t name, int64_t args, int64_t sig);
int64_t jc_jmx_mbs_create_loader_args(int64_t s, int64_t cls, int64_t name, int64_t loader, int64_t args, int64_t sig);
int64_t jc_jmx_mbs_instantiate_1(int64_t s, int64_t cls);
int64_t jc_jmx_mbs_create_2(int64_t s, int64_t cls, int64_t name) { return jc_jmx_mbs_create_args(s, cls, name, 0, 0); }
int64_t jc_jmx_mbs_create_3(int64_t s, int64_t cls, int64_t name, int64_t l) { (void)l; return jc_jmx_mbs_create_args(s, cls, name, 0, 0); }
int64_t jc_jmx_mbs_create_args(int64_t s, int64_t cls, int64_t name, int64_t args, int64_t sig) {
  if (jmx_remote_is(s)) return remote_mbs_create(remote_of(s), cls, name, args, sig);
  if (s && !jmx_local_mbs_is(s)) {
    int64_t a[4] = {cls, name, args, sig};
    return ext_mbs_call(s, "createMBean", "(Ljava/lang/String;Ljavax/management/ObjectName;[Ljava/lang/Object;[Ljava/lang/String;)Ljavax/management/ObjectInstance;", 4, a);
  }
  return jc_jmx_mbs_create_loader_args(s, cls, name, 0, args, sig);
}
static int64_t instantiate(int64_t clsname, int64_t args, int64_t sig) {
  (void)sig; char *cn = mgmt_utf8(clsname); if (!cn) jc_throw_null();
  char in[512]; size_t n = strlen(cn); if (n >= sizeof in) n = sizeof in - 1; for (size_t i = 0; i < n; i++) in[i] = cn[i] == '.' ? '/' : cn[i]; in[n] = 0;
  jc_class *k = jc_class_for_name(in); if (!k) { mgmt_throw("javax/management/ReflectionException", "class not found"); return 0; }
  jc_ensure_class(k); int argc = mgmt_alen(args);
  if (!argc) return jc_reflect_class_newInstance((int64_t)(intptr_t)k);
  int64_t params = mgmt_array("[Ljava/lang/Class;", argc); int64_t ctor = jc_reflect_getDeclaredConstructor((int64_t)(intptr_t)k, params);
  return jc_reflect_constructor_newInstance(ctor, args);
}
int64_t jc_jmx_mbs_create_loader_args(int64_t s, int64_t cls, int64_t name, int64_t l, int64_t args, int64_t sig) {
  if (jmx_remote_is(s)) return remote_mbs_create(remote_of(s), cls, name, args, sig);
  if (s && !jmx_local_mbs_is(s)) {
    int64_t a[5] = {cls, name, l, args, sig};
    return ext_mbs_call(s, "createMBean", "(Ljava/lang/String;Ljavax/management/ObjectName;Ljavax/management/ObjectName;[Ljava/lang/Object;[Ljava/lang/String;)Ljavax/management/ObjectInstance;", 5, a);
  }
  (void)l; int64_t obj = instantiate(cls, args, sig); return mbs_register(s, obj, name);
}
void jc_jmx_mbs_unregister(int64_t s, int64_t name) {
  if (jmx_remote_is(s)) {
    jmx_remote_conn *r = remote_of(s);
    int64_t a = mgmt_array("[Ljava/lang/Object;", 1); mgmt_aset(a, 0, remote_objname_text(name));
    (void)remote_call(r, "jcUnregisterMBean", "(Ljava/lang/String;)V", a); return;
  }
  if (s && !jmx_local_mbs_is(s)) { (void)ext_mbs_call(s, "unregisterMBean", "(Ljavax/management/ObjectName;)V", 1, &name); return; }
  jmx_mbserver *m = mbs_of(s); jmx_entry **pp = &m->entries;
  while (*pp) { if (jc_jmx_objname_equals((*pp)->name, name)) { jmx_entry *e = *pp; jc_jmx_mbeanreg_preDeregister(e->object); *pp = e->next; jc_jmx_mbeanreg_postDeregister(e->object); return; } pp = &(*pp)->next; }
  mgmt_throw_instance_not_found(name);
}
int64_t jc_jmx_mbs_getObjectInstance(int64_t s, int64_t name) {
  if (jmx_remote_is(s)) return remote_mbs_getObjectInstance(remote_of(s), name);
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getObjectInstance", "(Ljavax/management/ObjectName;)Ljavax/management/ObjectInstance;", 1, &name);
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, name); if (!e) { mgmt_throw_instance_not_found(name); return 0; } return oi_new(e->name, e->class_name);
}
int32_t jc_jmx_mbs_isRegistered(int64_t s, int64_t name) {
  if (jmx_remote_is(s)) {
    jmx_remote_conn *r = remote_of(s);
    int64_t a = mgmt_array("[Ljava/lang/Object;", 1); mgmt_aset(a, 0, remote_objname_text(name));
    int64_t res = remote_call(r, "jcIsRegistered", "(Ljava/lang/String;)Ljava/lang/Boolean;", a);
    return res ? (int32_t)jc_unbox(res) : 0;
  }
  if (s && !jmx_local_mbs_is(s)) {
    int64_t res = ext_mbs_call(s, "isRegistered", "(Ljavax/management/ObjectName;)Z", 1, &name);
    return res ? (int32_t)jc_unbox(res) : 0;
  }
  return mbs_find(mbs_of(s), name) != NULL;
}
int64_t jc_jmx_mbs_getMBeanCount(int64_t s) {
  if (jmx_remote_is(s)) {
    jmx_remote_conn *r = remote_of(s);
    return remote_call(r, "jcGetMBeanCount", "()Ljava/lang/Integer;", remote_arg1(0));
  }
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getMBeanCount", "()Ljava/lang/Integer;", 0, NULL);
  int32_t n = 0; for (jmx_entry *e = mbs_of(s)->entries; e; e = e->next) n++; return mgmt_box_int(n);
}
static void query_set_server(int64_t q, int64_t s) {
  if (!q) return; jc_class *qk = jc_class_of(q); if (qk && !strcmp(qk->name, "javax/management/ObjectName")) return;
  jc_class *iface = jc_class_for_name("javax/management/QueryExp"); if (!iface) return;
  void *fn = jc_itab_lookup_opt(qk, iface, "setMBeanServer", "(Ljavax/management/MBeanServer;)V"); if (fn) ((void (*)(int64_t, int64_t))fn)(q, s);
}
static int32_t query_match(jmx_entry *e, int64_t pat, int64_t q) {
  if (pat) { jc_class *pk = jc_class_of(pat); if (!pk || strcmp(pk->name, "javax/management/ObjectName") || !jc_jmx_objname_apply(pat, e->name)) return 0; }
  if (!q) return 1; jc_class *qk = jc_class_of(q); if (!qk) return 1;
  if (!strcmp(qk->name, "javax/management/ObjectName")) return jc_jmx_objname_apply(q, e->name);
  jc_class *iface = jc_class_for_name("javax/management/QueryExp"); if (!iface) return 1;
  void *fn = jc_itab_lookup_opt(qk, iface, "apply", "(Ljavax/management/ObjectName;)Z"); return fn ? ((int32_t (*)(int64_t, int64_t))fn)(q, e->name) : 1;
}
int64_t jc_jmx_mbs_queryNames(int64_t s, int64_t pat, int64_t q) {
  if (jmx_remote_is(s)) return remote_mbs_queryNames(remote_of(s), pat, q);
  if (s && !jmx_local_mbs_is(s)) {
    int64_t a[2] = {pat, q};
    return ext_mbs_call(s, "queryNames", "(Ljavax/management/ObjectName;Ljavax/management/QueryExp;)Ljava/util/Set;", 2, a);
  }
  jmx_mbserver *m = mbs_of(s); query_set_server(q, s); int64_t set = mgmt_set_new();
  for (jmx_entry *e = m->entries; e; e = e->next) if (query_match(e, pat, q)) jc_set_add(set, e->name);
  query_set_server(q, 0); return set;
}
int64_t jc_jmx_mbs_queryMBeans(int64_t s, int64_t pat, int64_t q) {
  if (jmx_remote_is(s)) return remote_mbs_queryMBeans(remote_of(s), pat, q);
  if (s && !jmx_local_mbs_is(s)) {
    int64_t a[2] = {pat, q};
    return ext_mbs_call(s, "queryMBeans", "(Ljavax/management/ObjectName;Ljavax/management/QueryExp;)Ljava/util/Set;", 2, a);
  }
  jmx_mbserver *m = mbs_of(s); query_set_server(q, s); int64_t set = mgmt_set_new();
  for (jmx_entry *e = m->entries; e; e = e->next) if (query_match(e, pat, q)) jc_set_add(set, oi_new(e->name, e->class_name));
  query_set_server(q, 0); return set;
}
int64_t jc_jmx_mbs_getDefaultDomain(int64_t s) {
  if (jmx_remote_is(s)) return remote_call(remote_of(s), "jcGetDefaultDomain", "()Ljava/lang/String;", remote_arg1(0));
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getDefaultDomain", "()Ljava/lang/String;", 0, NULL);
  return mbs_of(s)->dom;
}
int64_t jc_jmx_mbs_getDomains(int64_t s) {
  if (jmx_remote_is(s)) return remote_call(remote_of(s), "jcGetDomains", "()[Ljava/lang/String;", remote_arg1(0));
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getDomains", "()[Ljava/lang/String;", 0, NULL);
  jmx_mbserver *m = mbs_of(s); int32_t max = 0; for (jmx_entry *e = m->entries; e; e = e->next) max++;
  char **d = (char **)GC_MALLOC(sizeof(char *) * (size_t)(max > 0 ? max : 1)); int32_t n = 0;
  for (jmx_entry *e = m->entries; e; e = e->next) {
    jmx_objname *on = (jmx_objname *)mgmt_state(e->name); if (!on) continue; int seen = 0;
    for (int32_t i = 0; i < n; i++) if (!strcmp(d[i], on->domain)) { seen = 1; break; }
    if (!seen) d[n++] = mgmt_dup(on->domain);
  }
  int64_t a = mgmt_array("[Ljava/lang/String;", n); for (int32_t i = 0; i < n; i++) mgmt_aset(a, i, mgmt_str(d[i])); return a;
}
static int64_t mbs_get_attr(int64_t self, int64_t name, int64_t attr) {
  jmx_mbserver *m = mbs_of(self); jmx_entry *e = mbs_find(m, name); if (!e) { mgmt_throw_instance_not_found(name); return 0; }
  int64_t obj = e->object; char *a = mgmt_utf8(attr);
  if (platform_kind(obj)) { int64_t out = 0; if (!pattr_get(obj, a, &out)) { mgmt_bean_state *st = bstate(obj); if (st && st->kind == MGMT_DELEGATE) mgmt_throw("javax/management/AttributeNotFoundException", NULL); else mgmt_throw_attr_not_found(a); return 0; } return out; }
  if (!strcmp(mgmt_class_c(obj), "javax/management/StandardMBean")) return jc_jmx_stdmbean_getAttribute(obj, attr);
  if (is_dynamic(obj)) { int64_t out = 0; if (!dynamic_get(obj, attr, &out)) { mgmt_throw("javax/management/AttributeNotFoundException", a ? a : "attr"); return 0; } return out; }
  int64_t gm = getter_for((int64_t)(intptr_t)jc_class_of(obj), a, NULL); if (!gm) { mgmt_throw_attr_not_found(a); return 0; } return invoke_noargs(gm, obj);
}
int64_t jc_jmx_mbs_getAttribute(int64_t s, int64_t n, int64_t a) {
  if (jmx_remote_is(s)) return remote_mbs_getAttribute(remote_of(s), n, a);
  if (s && !jmx_local_mbs_is(s)) { int64_t args[2] = {n, a}; return ext_mbs_call(s, "getAttribute", "(Ljavax/management/ObjectName;Ljava/lang/String;)Ljava/lang/Object;", 2, args); }
  return mbs_get_attr(s, n, a);
}
static void mbs_set_attr(int64_t self, int64_t name, int64_t attr) {
  jmx_mbserver *m = mbs_of(self); jmx_entry *e = mbs_find(m, name); if (!e) { mgmt_throw_instance_not_found(name); return; }
  int64_t obj = e->object, an = jc_jmx_attribute_getName(attr); char *a = mgmt_utf8(an); if (!a) jc_throw_null();
  if (platform_kind(obj)) { if (!pattr_set(obj, a, jc_jmx_attribute_getValue(attr))) { mgmt_bean_state *st = bstate(obj); if (st && st->kind == MGMT_DELEGATE) mgmt_throw("javax/management/AttributeNotFoundException", NULL); else mgmt_throw_attr_not_found(a); } return; }
  if (!strcmp(mgmt_class_c(obj), "javax/management/StandardMBean")) { jc_jmx_stdmbean_setAttribute(obj, attr); return; }
  if (is_dynamic(obj)) { if (!dynamic_set(obj, attr)) mgmt_throw("javax/management/AttributeNotFoundException", a); return; }
  int64_t sm = setter_for((int64_t)(intptr_t)jc_class_of(obj), a); if (!sm) { mgmt_throw_attr_not_found(a); return; }
  int64_t args = mgmt_array("[Ljava/lang/Object;", 1); mgmt_aset(args, 0, jc_jmx_attribute_getValue(attr)); (void)jc_reflect_method_invoke(sm, obj, args);
}
void jc_jmx_mbs_setAttribute(int64_t s, int64_t n, int64_t a) {
  if (jmx_remote_is(s)) { remote_mbs_setAttribute(remote_of(s), n, a); return; }
  if (s && !jmx_local_mbs_is(s)) { int64_t args[2] = {n, a}; (void)ext_mbs_call(s, "setAttribute", "(Ljavax/management/ObjectName;Ljavax/management/Attribute;)V", 2, args); return; }
  mbs_set_attr(s, n, a);
}
int64_t jc_jmx_mbs_getAttributes(int64_t s, int64_t n, int64_t names) {
  if (jmx_remote_is(s)) return remote_mbs_getAttributes(remote_of(s), n, names);
  if (s && !jmx_local_mbs_is(s)) { int64_t args[2] = {n, names}; return ext_mbs_call(s, "getAttributes", "(Ljavax/management/ObjectName;[Ljava/lang/String;)Ljavax/management/AttributeList;", 2, args); }
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, n); if (!e) { mgmt_throw_instance_not_found(n); return 0; }
  int64_t obj = e->object;
  if (platform_kind(obj)) {
    int64_t out = mgmt_obj("javax/management/AttributeList"); if (out) jc_list_init(out); int32_t k = mgmt_alen(names);
    for (int32_t i = 0; i < k; i++) { int64_t nm = mgmt_aget(names, i); char *a = mgmt_utf8(nm); int64_t v = 0; if (a && pattr_get(obj, a, &v)) { int64_t at = mgmt_obj("javax/management/Attribute"); jc_jmx_attribute_init(at, nm, v); if (out) jc_list_add(out, at); } }
    return out;
  }
  if (!strcmp(mgmt_class_c(obj), "javax/management/StandardMBean")) return jc_jmx_stdmbean_getAttributes(obj, names);
  if (is_dynamic(obj)) { int64_t out = 0; if (dynamic_get_attrs(obj, names, &out)) return out; }
  int64_t out = mgmt_obj("javax/management/AttributeList"); if (out) jc_list_init(out); int32_t k = mgmt_alen(names);
  for (int32_t i = 0; i < k; i++) { int64_t nm = mgmt_aget(names, i); char *a = mgmt_utf8(nm); int64_t gm = getter_for((int64_t)(intptr_t)jc_class_of(obj), a, NULL); if (!gm) continue; int64_t at = mgmt_obj("javax/management/Attribute"); jc_jmx_attribute_init(at, nm, invoke_noargs(gm, obj)); if (out) jc_list_add(out, at); }
  return out;
}
int64_t jc_jmx_mbs_setAttributes(int64_t s, int64_t n, int64_t attrs) {
  if (jmx_remote_is(s)) return remote_mbs_setAttributes(remote_of(s), n, attrs);
  if (s && !jmx_local_mbs_is(s)) { int64_t args[2] = {n, attrs}; return ext_mbs_call(s, "setAttributes", "(Ljavax/management/ObjectName;Ljavax/management/AttributeList;)Ljavax/management/AttributeList;", 2, args); }
  jmx_mbserver *m = mbs_of(s); if (!mbs_find(m, n)) { mgmt_throw_instance_not_found(n); return 0; }
  int64_t out = mgmt_obj("javax/management/AttributeList"); if (out) jc_list_init(out); if (!attrs) return out; jc_list *l = (jc_list *)(intptr_t)attrs;
  for (int32_t i = 0; i < l->size; i++) { int64_t a = l->elems[i]; if (!a) continue; mbs_set_attr(s, n, a); if (out) jc_list_add(out, a); } return out;
}
int64_t jc_jmx_mbs_invoke(int64_t s, int64_t n, int64_t op, int64_t args, int64_t sig) {
  if (jmx_remote_is(s)) return remote_mbs_invoke(remote_of(s), n, op, args, sig);
  if (s && !jmx_local_mbs_is(s)) { int64_t a[4] = {n, op, args, sig}; return ext_mbs_call(s, "invoke", "(Ljavax/management/ObjectName;Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", 4, a); }
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, n); if (!e) { mgmt_throw_instance_not_found(n); return 0; }
  int64_t obj = e->object; char *o = mgmt_utf8(op); if (!o) jc_throw_null();
  if (platform_kind(obj)) return pinvoke(obj, o, args);
  if (!strcmp(mgmt_class_c(obj), "javax/management/StandardMBean")) return jc_jmx_stdmbean_invoke(obj, op, args, sig);
  if (is_dynamic(obj)) { int64_t out = 0; if (!dynamic_invoke(obj, op, args, sig, &out)) mgmt_throw_no_operation(o); return out; }
  int64_t im = find_method_walk((int64_t)(intptr_t)jc_class_of(obj), o, NULL, mgmt_alen(args), 1);
  if (!im) { mgmt_throw_no_operation(o); return 0; } return jc_reflect_method_invoke(im, obj, args);
}
int64_t jc_jmx_mbs_getMBeanInfo(int64_t s, int64_t n) {
  if (jmx_remote_is(s)) {
    jmx_remote_conn *r = remote_of(s);
    int64_t a = mgmt_array("[Ljava/lang/Object;", 1); mgmt_aset(a, 0, remote_objname_text(n));
    int64_t res = remote_call(r, "jcGetMBeanInfo", "(Ljava/lang/String;)[Ljava/lang/String;", a);
    if (!res || mgmt_alen(res) < 2) return 0;
    return mi_new(mgmt_aget(res, 0), mgmt_aget(res, 1),
                  mgmt_array("[Ljavax/management/MBeanAttributeInfo;", 0),
                  mgmt_array("[Ljavax/management/MBeanConstructorInfo;", 0),
                  mgmt_array("[Ljavax/management/MBeanOperationInfo;", 0),
                  mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0), 0);
  }
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getMBeanInfo", "(Ljavax/management/ObjectName;)Ljavax/management/MBeanInfo;", 1, &n);
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, n); if (!e) { mgmt_throw_instance_not_found(n); return 0; }
  int64_t obj = e->object; if (platform_kind(obj)) return pinfo(obj);
  if (!strcmp(mgmt_class_c(obj), "javax/management/StandardMBean")) return jc_jmx_stdmbean_getMBeanInfo(obj);
  if (is_dynamic(obj)) { int64_t out = 0; if (dynamic_info(obj, &out)) return out; }
  char *cn = mgmt_utf8(mbs_obj_class(obj)); return build_info_from_class((int64_t)(intptr_t)jc_class_of(obj), cn ? cn : "");
}
int32_t jc_jmx_mbs_isInstanceOf(int64_t s, int64_t n, int64_t cls) {
  if (jmx_remote_is(s)) {
    jmx_remote_conn *r = remote_of(s);
    int64_t a = mgmt_array("[Ljava/lang/Object;", 2);
    mgmt_aset(a, 0, remote_objname_text(n)); mgmt_aset(a, 1, cls);
    int64_t res = remote_call(r, "jcIsInstanceOf", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Boolean;", a);
    return res ? (int32_t)jc_unbox(res) : 0;
  }
  if (s && !jmx_local_mbs_is(s)) { int64_t a[2] = {n, cls}; int64_t res = ext_mbs_call(s, "isInstanceOf", "(Ljavax/management/ObjectName;Ljava/lang/String;)Z", 2, a); return res ? (int32_t)jc_unbox(res) : 0; }
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, n); if (!e) { mgmt_throw_instance_not_found(n); return 0; }
  char *cn = mgmt_utf8(cls); if (!cn) return 0; char *ec = mgmt_utf8(e->class_name); if (ec && !strcmp(ec, cn)) return 1;
  char in[512]; size_t l = strlen(cn); if (l >= sizeof in) l = sizeof in - 1; for (size_t i = 0; i < l; i++) in[i] = cn[i] == '.' ? '/' : cn[i]; in[l] = 0;
  jc_class *k = jc_class_for_name(in); return k ? jc_instanceof(e->object, k) : 0;
}
int64_t jc_jmx_mbs_instantiate_args(int64_t s, int64_t cls, int64_t args, int64_t sig) {
  if (jmx_remote_is(s)) {
    jmx_remote_conn *r = remote_of(s);
    int64_t a = mgmt_array("[Ljava/lang/Object;", 3);
    mgmt_aset(a, 0, cls); mgmt_aset(a, 1, args); mgmt_aset(a, 2, sig);
    return remote_call(r, "jcInstantiate", "(Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", a);
  }
  if (s && !jmx_local_mbs_is(s)) { int64_t a[3] = {cls, args, sig}; return ext_mbs_call(s, "instantiate", "(Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", 3, a); }
  return instantiate(cls, args, sig);
}
int64_t jc_jmx_mbs_instantiate_1(int64_t s, int64_t cls) { return jc_jmx_mbs_instantiate_args(s, cls, 0, 0); }
int64_t jc_jmx_mbs_instantiate_loader(int64_t s, int64_t cls, int64_t l) { (void)l; return jc_jmx_mbs_instantiate_args(s, cls, 0, 0); }
int64_t jc_jmx_mbs_instantiate_loader_args(int64_t s, int64_t cls, int64_t l, int64_t args, int64_t sig) { (void)l; return jc_jmx_mbs_instantiate_args(s, cls, args, sig); }
int64_t jc_jmx_mbs_getClassLoader(int64_t s, int64_t n) {
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getClassLoaderFor", "(Ljavax/management/ObjectName;)Ljava/lang/ClassLoader;", 1, &n);
  (void)s; (void)n; return jc_classloader_getSystem();
}
int64_t jc_jmx_mbs_getClassLoaderRepository(int64_t s) {
  if (s && !jmx_local_mbs_is(s)) return ext_mbs_call(s, "getClassLoaderRepository", "()Ljavax/management/loading/ClassLoaderRepository;", 0, NULL);
  (void)s; return 0;
}
void jc_jmx_mbs_addListener(int64_t s, int64_t n, int64_t l, int64_t f, int64_t h) {
  if (jmx_remote_is(s)) { remote_mbs_add_listener(remote_of(s), n, l, f, h); return; }
  if (s && !jmx_local_mbs_is(s)) { int64_t a[4] = {n, l, f, h}; (void)ext_mbs_call(s, "addNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", 4, a); return; }
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, n); if (!e) { mgmt_throw_instance_not_found(n); return; }
  if (!l) jc_throw_null(); for (jmx_listener_entry *x = e->listeners; x; x = x->next) if (x->listener == l && x->filter == f && x->handback == h) return;
  jmx_listener_entry *x = (jmx_listener_entry *)GC_MALLOC(sizeof(jmx_listener_entry)); x->listener = l; x->filter = f; x->handback = h; x->next = e->listeners; e->listeners = x;
}
void jc_jmx_mbs_addListener_name(int64_t s, int64_t n, int64_t ln, int64_t f, int64_t h) {
  if (s && !jmx_local_mbs_is(s)) { int64_t a[4] = {n, ln, f, h}; (void)ext_mbs_call(s, "addNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/ObjectName;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", 4, a); return; }
  (void)ln; (void)f; (void)h; if (!mbs_find(mbs_of(s), n)) mgmt_throw_instance_not_found(n);
}
static void remove_listener(int64_t s, int64_t n, int64_t l, int64_t f, int64_t h, int all) {
  jmx_mbserver *m = mbs_of(s); jmx_entry *e = mbs_find(m, n); if (!e) { mgmt_throw_instance_not_found(n); return; }
  jmx_listener_entry **pp = &e->listeners; int rem = 0;
  while (*pp) { jmx_listener_entry *x = *pp; int ok = all ? (x->listener == l && x->filter == f && x->handback == h) : (x->listener == l); if (ok) { *pp = x->next; rem = 1; } else pp = &x->next; }
  if (!rem) mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
}
void jc_jmx_mbs_removeListener(int64_t s, int64_t n, int64_t l) {
  if (jmx_remote_is(s)) { remote_mbs_remove_listener(remote_of(s), l, 0, 0, 0); return; }
  if (s && !jmx_local_mbs_is(s)) { int64_t a[2] = {n, l}; (void)ext_mbs_call(s, "removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/NotificationListener;)V", 2, a); return; }
  remove_listener(s, n, l, 0, 0, 0);
}
void jc_jmx_mbs_removeListener_all(int64_t s, int64_t n, int64_t l, int64_t f, int64_t h) {
  if (jmx_remote_is(s)) { remote_mbs_remove_listener(remote_of(s), l, 1, f, h); return; }
  if (s && !jmx_local_mbs_is(s)) { int64_t a[4] = {n, l, f, h}; (void)ext_mbs_call(s, "removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", 4, a); return; }
  remove_listener(s, n, l, f, h, 1);
}
void jc_jmx_mbs_removeListener_name(int64_t s, int64_t n, int64_t ln) {
  if (s && !jmx_local_mbs_is(s)) { int64_t a[2] = {n, ln}; (void)ext_mbs_call(s, "removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/ObjectName;)V", 2, a); return; }
  (void)ln; if (!mbs_find(mbs_of(s), n)) mgmt_throw_instance_not_found(n);
}
void jc_jmx_mbs_removeListener_name_all(int64_t s, int64_t n, int64_t ln, int64_t f, int64_t h) {
  if (s && !jmx_local_mbs_is(s)) { int64_t a[4] = {n, ln, f, h}; (void)ext_mbs_call(s, "removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/ObjectName;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", 4, a); return; }
  (void)ln; (void)f; (void)h; if (!mbs_find(mbs_of(s), n)) mgmt_throw_instance_not_found(n);
}
int64_t jc_jmx_msf_create_domain(int64_t dom) { int64_t o = mbs_new(dom, 1); remember_server(o); return o; }
int64_t jc_jmx_msf_create_default(void) { return jc_jmx_msf_create_domain(mgmt_str("DefaultDomain")); }
int64_t jc_jmx_msf_new_domain(int64_t dom) { int64_t o = mbs_new(dom, 0); remember_server(o); return o; }
int64_t jc_jmx_msf_new_default(void) { return jc_jmx_msf_new_domain(mgmt_str("DefaultDomain")); }
void jc_jmx_msf_release(int64_t s) {
  jmx_mbserver *m = s ? (jmx_mbserver *)mgmt_state(s) : NULL; if (!m) return;
  jmx_mbserver **pp = &g_mbservers; while (*pp) { if (*pp == m) { *pp = m->next; m->tracked = 0; break; } pp = &(*pp)->next; }
}
int64_t jc_jmx_msf_find(int64_t id) {
  int64_t list = mgmt_obj("java/util/ArrayList"); if (list) jc_list_init(list);
  char *aid = id ? mgmt_utf8(id) : NULL;
  for (jmx_mbserver *m = g_mbservers; m; m = m->next) {
    if (aid && aid[0]) { char b[32]; snprintf(b, sizeof b, "%d", m->id); if (strcmp(aid, b)) continue; }
    for (int32_t i = 0; i < g_all_count; i++) if (g_all_servers[i] && mgmt_state(g_all_servers[i]) == m) { jc_list_add(list, g_all_servers[i]); break; }
  }
  return list;
}
int64_t jc_jmx_mbsdel_getMBeanServerId(int64_t s) { (void)s; return mgmt_str("jc-mbean-server"); }
int64_t jc_jmx_mbsdel_getSpecificationName(int64_t s) { (void)s; return mgmt_str("Java Management Extensions"); }
int64_t jc_jmx_mbsdel_getSpecificationVersion(int64_t s) { (void)s; return mgmt_str("1.4"); }
int64_t jc_jmx_mbsdel_getSpecificationVendor(int64_t s) { (void)s; return mgmt_str("Oracle Corporation"); }
int64_t jc_jmx_mbsdel_getImplementationName(int64_t s) { (void)s; return mgmt_str("jc"); }
int64_t jc_jmx_mbsdel_getImplementationVersion(int64_t s) { (void)s; return mgmt_str("1.0"); }
int64_t jc_jmx_mbsdel_getImplementationVendor(int64_t s) { (void)s; return mgmt_str("jc"); }
int64_t jc_jmx_mbeanex_getTarget(int64_t s) { return s ? *(int64_t *)((char *)(intptr_t)s + 40) : 0; }
void jc_jmx_badattr_init(int64_t s, int64_t v) { if (!s) jc_throw_null(); char *m = v ? mgmt_utf8(jc_obj_toString(v)) : mgmt_dup("null"); jc_throwable_init(s, mgmt_str(m ? m : "null")); *(int64_t *)((char *)(intptr_t)s + 40) = v; }
int64_t jc_jmx_badattr_toString(int64_t s) { int64_t m = jc_throwable_getMessage(s); int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str("BadAttributeValueException: ")); if (m) jc_sb_append_str(sb, m); return jc_sb_to_string(sb); }

/* ManagementFactory */
static int64_t platform_server(void) {
  if (g_platform_server) return g_platform_server;
  g_platform_server = mbs_new(mgmt_str("DefaultDomain"), 0); remember_server(g_platform_server);
  jmx_mbserver *m = (jmx_mbserver *)mgmt_state(g_platform_server);
  static const struct { const char *n; int32_t k, i; } regs[] = {
    {"java.lang:type=Runtime", MGMT_RUNTIME, 0}, {"java.lang:type=Memory", MGMT_MEMORY, 0}, {"java.lang:type=Threading", MGMT_THREAD, 0},
    {"java.lang:type=ClassLoading", MGMT_CLASSLOADING, 0}, {"java.lang:type=OperatingSystem", MGMT_OS, 0}, {"java.lang:type=Compilation", MGMT_COMPILATION, 0},
    {"java.lang:type=MemoryPool,name=Eden Space", MGMT_POOL, 0}, {"java.lang:type=MemoryPool,name=Tenured Gen", MGMT_POOL, 1},
    {"java.lang:type=MemoryPool,name=Metaspace", MGMT_POOL, 2}, {"java.lang:type=MemoryManager,name=JC_GC", MGMT_GC, 0},
    {"java.lang:type=GarbageCollector,name=JC_GC", MGMT_GC, 0},
    {"jdk.management.jfr:type=FlightRecorder", MGMT_JFR, 0},
  };
  for (size_t i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
    int64_t obj = regs[i].k == MGMT_POOL ? pool_bean(regs[i].i) : regs[i].k == MGMT_GC ? gc_bean() : regs[i].k == MGMT_JFR ? mgmt_jfr_mxbean() : bean_singleton(regs[i].k);
    int64_t on = on_from_text(regs[i].n, 0); if (obj && on) mbs_add(m, on, obj);
  }
  return g_platform_server;
}
int64_t jc_mgmt_mf_platform_server(int64_t s) { (void)s; return platform_server(); }
int64_t jc_mgmt_mf_pools(int64_t s) { (void)s; int64_t l = mgmt_list_new(); for (int i = 0; i < 3; i++) jc_list_add(l, pool_bean(i)); return l; }
int64_t jc_mgmt_mf_managers(int64_t s) { (void)s; int64_t l = mgmt_list_new(); jc_list_add(l, gc_bean()); return l; }
int64_t jc_mgmt_mf_gcs(int64_t s) { (void)s; int64_t l = mgmt_list_new(); jc_list_add(l, gc_bean()); return l; }
static int32_t kind_from_class(int64_t cls) {
  if (!cls) return -1; const char *n = ((jc_class *)(intptr_t)cls)->name; if (!n) return -1;
  if (!strcmp(n,"java/lang/management/RuntimeMXBean")) return MGMT_RUNTIME;
  if (!strcmp(n,"java/lang/management/MemoryMXBean")) return MGMT_MEMORY;
  if (!strcmp(n,"java/lang/management/ThreadMXBean") || !strcmp(n,"com/sun/management/ThreadMXBean")) return MGMT_THREAD;
  if (!strcmp(n,"java/lang/management/ClassLoadingMXBean")) return MGMT_CLASSLOADING;
  if (!strcmp(n,"java/lang/management/OperatingSystemMXBean") || !strcmp(n,"com/sun/management/OperatingSystemMXBean")) return MGMT_OS;
  if (!strcmp(n,"java/lang/management/CompilationMXBean")) return MGMT_COMPILATION;
  if (!strcmp(n,"java/lang/management/GarbageCollectorMXBean") || !strcmp(n,"com/sun/management/GarbageCollectorMXBean")) return MGMT_GC;
  if (!strcmp(n,"java/lang/management/MemoryManagerMXBean")) return MGMT_MANAGER;
  if (!strcmp(n,"com/sun/management/HotSpotDiagnosticMXBean")) return MGMT_HOTSPOT;
  if (!strcmp(n,"jdk/management/jfr/FlightRecorderMXBean")) return MGMT_JFR;
  return -1;
}
int64_t jc_mgmt_mf_bean(int64_t cls) {
  int k = kind_from_class(cls); if (k >= 0 && k <= 5) return bean_singleton(k); if (k == MGMT_GC || k == MGMT_MANAGER) return gc_bean(); if (k == MGMT_HOTSPOT) return hotspot_bean(); if (k == MGMT_JFR) return mgmt_jfr_mxbean(); return 0;
}
int64_t jc_mgmt_mf_beans(int64_t cls) {
  int64_t l = mgmt_list_new(); jc_class *k = cls ? (jc_class *)(intptr_t)cls : NULL;
  if (k && k->name && !strcmp(k->name, "java/lang/management/MemoryPoolMXBean")) { for (int i = 0; i < 3; i++) jc_list_add(l, pool_bean(i)); return l; }
  int64_t b = jc_mgmt_mf_bean(cls); if (b) jc_list_add(l, b); return l;
}
int64_t jc_mgmt_mf_conn_bean(int64_t c, int64_t cls) { (void)c; return jc_mgmt_mf_bean(cls); }
int64_t jc_mgmt_mf_conn_beans(int64_t c, int64_t cls) { (void)c; return jc_mgmt_mf_beans(cls); }
int64_t jc_mgmt_mf_proxy(int64_t c, int64_t name, int64_t cls) {
  (void)c; (void)cls; char *n = mgmt_utf8(name); if (!n) return 0;
  if (strstr(n,"type=Runtime")) return bean_singleton(MGMT_RUNTIME);
  if (!strcmp(n,"java.lang:type=Memory") || strstr(n,"type=Memory,")) return bean_singleton(MGMT_MEMORY);
  if (strstr(n,"type=Threading")) return bean_singleton(MGMT_THREAD);
  if (strstr(n,"type=ClassLoading")) return bean_singleton(MGMT_CLASSLOADING);
  if (strstr(n,"type=OperatingSystem")) return bean_singleton(MGMT_OS);
  if (strstr(n,"type=Compilation")) return bean_singleton(MGMT_COMPILATION);
  if (strstr(n,"type=MemoryPool")) { if (strstr(n,"Tenured Gen")) return pool_bean(1); if (strstr(n,"Metaspace")) return pool_bean(2); return pool_bean(0); }
  if (strstr(n,"type=GarbageCollector") || strstr(n,"type=MemoryManager")) return gc_bean();
  if (strstr(n,"type=FlightRecorder")) return mgmt_jfr_mxbean();
  return 0;
}
int64_t jc_mgmt_mf_interfaces(int64_t s) {
  (void)s; int64_t set = mgmt_set_new();
  static const char *ns[] = {"java/lang/management/RuntimeMXBean","java/lang/management/MemoryMXBean","java/lang/management/MemoryPoolMXBean","java/lang/management/MemoryManagerMXBean","java/lang/management/GarbageCollectorMXBean","java/lang/management/ThreadMXBean","java/lang/management/ClassLoadingMXBean","java/lang/management/OperatingSystemMXBean","java/lang/management/CompilationMXBean","java/lang/management/BufferPoolMXBean","com/sun/management/HotSpotDiagnosticMXBean","jdk/management/jfr/FlightRecorderMXBean"};
  for (size_t i = 0; i < sizeof(ns)/sizeof(ns[0]); i++) { jc_class *k = jc_class_for_name(ns[i]); if (k) jc_set_add(set, (int64_t)(intptr_t)k); }
  return set;
}

/* JMX remote API */
typedef struct { int64_t proto, host, path, text; int32_t port; } jmx_url;
static jmx_url *url_of(int64_t s) { if (!s) jc_throw_null(); return (jmx_url *)mgmt_state(s); }
static int url_proto_ok(const char *s) {
  if (!s || !*s) return 0;
  unsigned char c0 = (unsigned char)*s;
  if (!((c0>='a'&&c0<='z')||(c0>='A'&&c0<='Z'))) return 0;
  for (s++; *s; s++) { unsigned char c = (unsigned char)*s; if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='+'||c=='-')) return 0; }
  return 1;
}
static int url_prefix_ci(const char *s, const char *pre) {
  for (; *pre; s++, pre++) if (tolower((unsigned char)*s) != tolower((unsigned char)*pre)) return 0;
  return 1;
}
static int url_parse_int(const char *s, size_t n, int32_t *out) {
  if (!n) return 0;
  long long v = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    v = v * 10 + (s[i] - '0');
    if (v > INT_MAX) return 0;
  }
  *out = (int32_t)v; return 1;
}
static int64_t url_make(const char *proto_in, const char *host_in, int32_t port, const char *path_in) {
  if (!proto_in) proto_in = "jmxmp";
  char *p = mgmt_dup(proto_in); for (char *x = p; *x; x++) *x = (char)tolower((unsigned char)*x);
  if (!url_proto_ok(p)) { char msg[512]; snprintf(msg, sizeof msg, "Missing or invalid protocol name: \"%s\"", p); mgmt_throw("java/net/MalformedURLException", msg); return 0; }
  const char *h = host_in ? host_in : "", *pa = path_in ? path_in : "";
  if (!*h && port != 0) { mgmt_throw("java/net/MalformedURLException", "Cannot give port number without host name"); return 0; }
  if (port < 0) { char msg[64]; snprintf(msg, sizeof msg, "Bad port: %d", port); mgmt_throw("java/net/MalformedURLException", msg); return 0; }
  if (*pa && pa[0] != '/' && pa[0] != ';') { char msg[512]; snprintf(msg, sizeof msg, "Bad URL path: %s", pa); mgmt_throw("java/net/MalformedURLException", msg); return 0; }
  int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str("service:jmx:")); jc_sb_append_str(sb, mgmt_str(p)); jc_sb_append_str(sb, mgmt_str("://"));
  if (strchr(h, ':')) { jc_sb_append_char(sb, '['); jc_sb_append_str(sb, mgmt_str(h)); jc_sb_append_char(sb, ']'); }
  else if (*h) jc_sb_append_str(sb, mgmt_str(h));
  if (port != 0) { jc_sb_append_char(sb, ':'); jc_sb_append_int(sb, port); }
  if (*pa) jc_sb_append_str(sb, mgmt_str(pa)); int64_t txt = jc_sb_to_string(sb);
  int64_t o = mgmt_obj("javax/management/remote/JMXServiceURL"); if (!o) return 0;
  jmx_url *u = (jmx_url *)mgmt_salloc(o, sizeof(jmx_url)); u->proto = mgmt_str(p); u->host = mgmt_str(h); u->port = port; u->path = mgmt_str(pa); u->text = txt; return o;
}
static int64_t url_build(int64_t proto, int64_t host, int32_t port, int64_t path) {
  char *p = proto ? mgmt_utf8(proto) : mgmt_dup("jmxmp"), *h = host ? mgmt_utf8(host) : mgmt_dup(""), *pa = path ? mgmt_utf8(path) : mgmt_dup("");
  if (!p || !h || !pa) jc_throw_null();
  return url_make(p, h, port, pa);
}
void jc_jmx_jmxurl_init_str(int64_t s, int64_t text) {
  if (!s || !text) jc_throw_null(); char *str = mgmt_utf8(text); if (!str) jc_throw_null();
  size_t len = strlen(str);
  for (size_t i = 0; i < len; i++) { unsigned char c = (unsigned char)str[i]; if (c < 32 || c >= 127) { char msg[96]; snprintf(msg, sizeof msg, "Service URL contains non-ASCII character 0x%x", (unsigned)c); mgmt_throw("java/net/MalformedURLException", msg); return; } }
  if (!url_prefix_ci(str, "service:jmx:")) { mgmt_throw("java/net/MalformedURLException", "Service URL must start with service:jmx:"); return; }
  size_t proto_start = 12, proto_end = proto_start;
  while (proto_end < len && str[proto_end] != ':') proto_end++;
  if (proto_end + 3 > len || strncmp(str + proto_end, "://", 3) != 0) { mgmt_throw("java/net/MalformedURLException", "Missing \"://\" after protocol name"); return; }
  size_t pn = proto_end - proto_start; char *proto = (char *)GC_MALLOC(pn + 1); memcpy(proto, str + proto_start, pn); proto[pn] = 0;
  for (char *x = proto; *x; x++) *x = (char)tolower((unsigned char)*x);
  if (!url_proto_ok(proto)) { char msg[512]; snprintf(msg, sizeof msg, "Missing or invalid protocol name: \"%s\"", proto); mgmt_throw("java/net/MalformedURLException", msg); return; }
  size_t host_start = proto_end + 3, host_end = host_start; char *host = NULL;
  if (host_start < len && str[host_start] == '[') {
    const char *close = strchr(str + host_start, ']');
    if (!close) { mgmt_throw("java/net/MalformedURLException", "Bad host name: [ without ]"); return; }
    host_end = (size_t)(close - str) + 1; size_t hn = host_end - host_start - 2;
    host = (char *)GC_MALLOC(hn + 1); memcpy(host, str + host_start + 1, hn); host[hn] = 0;
    if (!strchr(host, ':')) { mgmt_throw("java/net/MalformedURLException", "Address inside [...] must be numeric IPv6 address"); return; }
  } else {
    while (host_end < len) { unsigned char c = (unsigned char)str[host_end]; if (!(isalnum(c) || c == '-' || c == '.')) break; host_end++; }
    size_t hn = host_end - host_start; host = (char *)GC_MALLOC(hn + 1); memcpy(host, str + host_start, hn); host[hn] = 0;
  }
  int32_t port = 0; size_t port_end = host_end;
  if (host_end < len && str[host_end] == ':') {
    if (!*host) { mgmt_throw("java/net/MalformedURLException", "Cannot give port number without host name"); return; }
    size_t ps = host_end + 1; port_end = ps; while (port_end < len && str[port_end] >= '0' && str[port_end] <= '9') port_end++;
    size_t pl = port_end - ps;
    if (!url_parse_int(str + ps, pl, &port)) {
      char msg[1024]; snprintf(msg, sizeof msg, "Bad port number: \"%.*s\": java.lang.NumberFormatException: For input string: \"%.*s\"", (int)pl, str + ps, (int)pl, str + ps);
      mgmt_throw("java/net/MalformedURLException", msg); return;
    }
  }
  int64_t u = url_make(proto, host, port, mgmt_dup(str + port_end)); if (u) mgmt_set_state(s, mgmt_state(u));
}
void jc_jmx_jmxurl_init_parts_path(int64_t s, int64_t proto, int64_t host, int32_t port, int64_t path) { int64_t u = url_build(proto, host, port, path); if (u) mgmt_set_state(s, mgmt_state(u)); }
void jc_jmx_jmxurl_init_parts(int64_t s, int64_t proto, int64_t host, int32_t port) { jc_jmx_jmxurl_init_parts_path(s, proto, host, port, mgmt_str("")); }
int64_t jc_jmx_jmxurl_getProtocol(int64_t s) { return url_of(s)->proto; }
int64_t jc_jmx_jmxurl_getHost(int64_t s) { return url_of(s)->host; }
int32_t jc_jmx_jmxurl_getPort(int64_t s) { return url_of(s)->port; }
int64_t jc_jmx_jmxurl_getURLPath(int64_t s) { return url_of(s)->path; }
int64_t jc_jmx_jmxurl_toString(int64_t s) { return url_of(s)->text; }
int32_t jc_jmx_jmxurl_equals(int64_t a, int64_t b) {
  if (a == b) return 1; if (!a || !b) return 0; jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (!ka || !kb || strcmp(ka->name, "javax/management/remote/JMXServiceURL") || strcmp(kb->name, "javax/management/remote/JMXServiceURL")) return 0;
  jmx_url *x = (jmx_url *)mgmt_state(a), *y = (jmx_url *)mgmt_state(b); return x && y && jc_str_equals(x->text, y->text);
}
int32_t jc_jmx_jmxurl_hashCode(int64_t s) { jmx_url *u = (jmx_url *)mgmt_state(s); return u ? jc_str_hashCode(u->text) : 0; }
typedef struct jmx_connserver jmx_connserver;
typedef struct jmx_rmi_conn_state jmx_rmi_conn_state;
typedef struct jmx_rmi_srv_listener {
  int32_t id;
  int64_t name;
  int64_t bridge;
  struct jmx_rmi_srv_listener *next;
} jmx_rmi_srv_listener;
struct jmx_rmi_conn_state {
  jmx_connserver *cs;
  int64_t mbs, self, proxy;
  char *id;
  int32_t closed, next_listener_id;
  jmx_rmi_srv_listener *listeners;
  struct jmx_rmi_conn_state *next;
};
struct jmx_connserver {
  jmx_nbs_state base;
  int64_t url, mbs, attrs;
  int32_t active;
  int64_t server_obj, server_proxy;
  int32_t reg_port, direct_port;
  int64_t direct_objid;
  char *jndi_url, *reg_host, *reg_name, *adv_host;
  jmx_rmi_conn_state *conns;
  struct jmx_connserver *next;
};

static jmx_connserver *g_active_cs;
static int32_t g_rmi_conn_seq;

static int32_t jmx_native_cs_is(int64_t s) {
  if (!s) return 0;
  const char *cn = mgmt_class_c(s);
  return !strcmp(cn, "javax/management/remote/rmi/RMIConnectorServer") ||
         !strcmp(cn, "javax/management/remote/JMXConnectorServer");
}
static int32_t jmx_native_conn_is(int64_t s) {
  return s && !strcmp(mgmt_class_c(s), "javax/management/remote/rmi/RMIConnector");
}
static jmx_connserver *cs_of(int64_t s) {
  if (!s) jc_throw_null();
  jmx_connserver *c = (jmx_connserver *)mgmt_state(s);
  if (!c) mgmt_throw("javax/management/RuntimeOperationsException", "bad connector server");
  return c;
}
static int64_t cs_new(int64_t url, int64_t mbs, int64_t env) {
  int64_t o = mgmt_obj("javax/management/remote/rmi/RMIConnectorServer");
  if (!o) return 0;
  jmx_connserver *s = (jmx_connserver *)mgmt_salloc(o, sizeof(jmx_connserver));
  s->base.info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  s->url = url; s->mbs = mbs ? mbs : platform_server();
  s->attrs = env ? env : mgmt_map_new();
  return o;
}
void jc_jmx_connserver_init(int64_t s) {
  jmx_connserver *c = (jmx_connserver *)mgmt_salloc(s, sizeof(jmx_connserver));
  c->base.info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  c->attrs = mgmt_map_new();
}
void jc_jmx_connserver_init_mbs(int64_t s, int64_t mbs) {
  jc_jmx_connserver_init(s);
  ((jmx_connserver *)mgmt_state(s))->mbs = mbs;
}
void jc_jmx_rmiserver_init(int64_t s, int64_t url, int64_t env) {
  jmx_connserver *c = (jmx_connserver *)mgmt_salloc(s, sizeof(jmx_connserver));
  c->base.info = mgmt_array("[Ljavax/management/MBeanNotificationInfo;", 0);
  c->url = url; c->mbs = platform_server(); c->attrs = env ? env : mgmt_map_new();
}
void jc_jmx_rmiserver_init_mbs(int64_t s, int64_t url, int64_t env, int64_t mbs) {
  jc_jmx_rmiserver_init(s, url, env);
  ((jmx_connserver *)mgmt_state(s))->mbs = mbs ? mbs : platform_server();
}

static int64_t jmx_env_value(int64_t env, const char *key) {
  int64_t k = mgmt_str(key);
  int64_t v = env ? jc_map_get(env, k) : 0;
  if (!v) v = jc_system_getProperty(k);
  return v;
}
static int64_t jmx_find_provider(int64_t url, int64_t env, const char *suffix, const char *iface) {
  if (!url) return 0;
  char *proto = mgmt_utf8(url_of(url)->proto);
  if (!proto) return 0;
  int64_t pv = jmx_env_value(env, "jmx.remote.protocol.provider.pkgs");
  if (!pv) return 0;
  if (strcmp(mgmt_class_c(pv), "java/lang/String") != 0) {
    mgmt_throw("javax/management/remote/JMXProviderException",
               "Value of jmx.remote.protocol.provider.pkgs parameter is not a String");
    return 0;
  }
  char *pkgs = mgmt_utf8(pv);
  if (!pkgs || !*pkgs) return 0;
  size_t plen = strlen(pkgs);
  if (pkgs[0] == '|' || pkgs[plen - 1] == '|' || strstr(pkgs, "||")) {
    mgmt_throw("javax/management/remote/JMXProviderException",
               "Value of jmx.remote.protocol.provider.pkgs contains an empty element");
    return 0;
  }
  iface = iface ? iface : "javax/management/remote/JMXConnectorProvider";
  jc_class *ik = jc_class_for_name(iface);
  char *copy = mgmt_dup(pkgs);
  char *part = copy;
  while (part && *part) {
    char *bar = strchr(part, '|');
    if (bar) *bar = 0;
    while (*part == ' ' || *part == '\t') part++;
    size_t n = strlen(part);
    while (n > 0 && (part[n - 1] == ' ' || part[n - 1] == '\t')) part[--n] = 0;
    if (n > 0) {
      char cname[1024];
      snprintf(cname, sizeof cname, "%s.%s.%s", part, proto, suffix);
      for (char *x = cname; *x; x++) if (*x == '.') *x = '/';
      jc_class *k = jc_class_for_name(cname);
      if (k) {
        jc_ensure_class(k);
        int64_t prov = jc_reflect_class_newInstance((int64_t)(intptr_t)k);
        if (!prov) {
          char msg[512]; snprintf(msg, sizeof msg, "Provider %s cannot be instantiated", cname);
          mgmt_throw("javax/management/remote/JMXProviderException", msg);
          return 0;
        }
        if (ik && !jc_instanceof(prov, ik)) {
          char msg[512]; snprintf(msg, sizeof msg, "Provider %s does not implement %s", cname, iface);
          mgmt_throw("javax/management/remote/JMXProviderException", msg);
          return 0;
        }
        return prov;
      }
    }
    if (!bar) break;
    part = bar + 1;
  }
  return 0;
}

int64_t jc_jmx_connserverfactory_new(int64_t url, int64_t env, int64_t mbs) {
  if (!url) { mgmt_throw("java/lang/NullPointerException", "null serviceURL"); return 0; }
  int64_t e = env ? env : mgmt_map_new();
  int64_t prov = jmx_find_provider(url, e, "ServerProvider", "javax/management/remote/JMXConnectorServerProvider");
  if (prov) {
    int64_t a[3] = {url, e, mbs ? mbs : 0};
    return mgmt_obj_call(prov, "javax/management/remote/JMXConnectorServerProvider",
                         "newJMXConnectorServer",
                         "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;Ljavax/management/MBeanServer;)Ljavax/management/remote/JMXConnectorServer;",
                         3, a);
  }
  char *proto = mgmt_utf8(url_of(url)->proto);
  if (!proto || strcmp(proto, "rmi") != 0) {
    char msg[512]; snprintf(msg, sizeof msg, "Unsupported protocol: %s", proto ? proto : "");
    mgmt_throw("java/net/MalformedURLException", msg);
    return 0;
  }
  return cs_new(url, mbs, e);
}

int64_t jc_jmx_connserver_getMBeanServer(int64_t s) {
  if (!jmx_native_cs_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXConnectorServer", "getMBeanServer", "()Ljavax/management/MBeanServer;", 0, NULL);
  return cs_of(s)->mbs;
}
void jc_jmx_connserver_setForwarder(int64_t s, int64_t f) {
  if (!jmx_native_cs_is(s)) { int64_t a[1] = {f}; (void)mgmt_obj_call(s, "javax/management/remote/JMXConnectorServer", "setMBeanServerForwarder", "(Ljavax/management/remote/MBeanServerForwarder;)V", 1, a); return; }
  if (f) cs_of(s)->mbs = f;
}
int64_t jc_jmx_connserver_getConnectionIds(int64_t s) {
  if (!jmx_native_cs_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXConnectorServerMBean", "getConnectionIds", "()[Ljava/lang/String;", 0, NULL);
  int64_t a = mgmt_array("[Ljava/lang/String;", cs_of(s)->active ? 1 : 0);
  if (cs_of(s)->active) mgmt_aset(a, 0, mgmt_str("1"));
  return a;
}
int64_t jc_jmx_connserver_getAddress(int64_t s) {
  if (!jmx_native_cs_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXAddressable", "getAddress", "()Ljavax/management/remote/JMXServiceURL;", 0, NULL);
  return cs_of(s)->url;
}
int64_t jc_jmx_connserver_getAttributes(int64_t s) {
  if (!jmx_native_cs_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXConnectorServer", "getAttributes", "()Ljava/util/Map;", 0, NULL);
  jmx_connserver *c = cs_of(s);
  int64_t m = mgmt_map_new();
  if (c->attrs) {
    jc_map *src = (jc_map *)(intptr_t)c->attrs;
    for (int32_t i = 0; i < src->size; i++) jc_map_put(m, src->keys[i], src->vals[i]);
  }
  return m;
}
int64_t jc_jmx_connserver_isActive(int64_t s) {
  if (!jmx_native_cs_is(s)) {
    int64_t res = mgmt_obj_call(s, "javax/management/remote/JMXConnectorServerMBean", "isActive", "()Z", 0, NULL);
    return res ? (int32_t)jc_unbox(res) : 0;
  }
  return cs_of(s)->active ? 1 : 0;
}

static char *jmx_dup_n(const char *s, size_t n) {
  char *o = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(o, s, n);
  o[n] = 0;
  return o;
}
static int jmx_parse_jndi_rmi(const char *rest, char **host, int32_t *port, char **name) {
  if (!rest) return 0;
  const char *p = rest;
  if (strncmp(p, "rmi://", 6) != 0) return 0;
  p += 6;
  const char *hs = p;
  if (*p == '[') {
    p++;
    while (*p && *p != ']') p++;
    if (*p == ']') p++;
  } else {
    while (*p && *p != ':' && *p != '/') p++;
  }
  size_t hn = (size_t)(p - hs);
  if (hn >= 2 && hs[0] == '[' && hs[hn - 1] == ']') { hs++; hn -= 2; }
  *host = jmx_dup_n(hs, hn);
  *port = 1099;
  if (*p == ':') {
    p++;
    long long v = 0;
    int any = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; any = 1; }
    if (any && v >= 0 && v <= 65535) *port = (int32_t)v;
  }
  if (*p == '/') p++;
  *name = mgmt_dup(p);
  return 1;
}

typedef struct { const char *host; int port; const char *name; } jmx_unbind_ctx;
static int64_t jmx_unbind_cb(void *vp) {
  jmx_unbind_ctx *x = (jmx_unbind_ctx *)vp;
  jc_rmi_registry_unbind_host(x->host, x->port, x->name);
  return 0;
}
static void jmx_try_unbind(const char *host, int port, const char *name) {
  if (!name || !*name) return;
  jmx_unbind_ctx ctx = {host && *host ? host : "127.0.0.1", port, name};
  int64_t out = 0, exc = 0;
  (void)jc_catch_java_call(jmx_unbind_cb, &ctx, &out, &exc);
}

void jc_jmx_connserver_start(int64_t s) {
  if (!s) jc_throw_null();
  if (!jmx_native_cs_is(s)) {
    (void)mgmt_obj_call(s, "javax/management/remote/JMXConnectorServerMBean", "start", "()V", 0, NULL);
    return;
  }
  jmx_connserver *c = cs_of(s);
  if (c->active) return;
  if (!c->url) { mgmt_throw("java/io/IOException", "no address"); return; }
  jmx_url *u = (jmx_url *)mgmt_state(c->url);
  char *proto = mgmt_utf8(u->proto);
  char *host = mgmt_utf8(u->host);
  char *path = mgmt_utf8(u->path);
  if (!proto || strcmp(proto, "rmi") != 0) {
    char msg[256]; snprintf(msg, sizeof msg, "Invalid protocol type: %s", proto ? proto : "");
    mgmt_throw("java/net/MalformedURLException", msg);
    return;
  }
  const char *adv = (host && *host && strcmp(host, "0.0.0.0") != 0) ? host : "127.0.0.1";
  c->adv_host = mgmt_dup(adv);
  char *reg_host = NULL, *reg_name = NULL;
  int32_t reg_port = 0;
  int is_jndi = path && !strncmp(path, "/jndi/rmi://", 12) &&
                jmx_parse_jndi_rmi(path + 6, &reg_host, &reg_port, &reg_name) && reg_port > 0;
  if (is_jndi) {
    c->jndi_url = mgmt_dup(path + 6);
    c->reg_host = reg_host;
    c->reg_port = reg_port;
    c->reg_name = reg_name;
    if (!*reg_host || !strcmp(reg_host, "localhost") || !strcmp(reg_host, "127.0.0.1") || !strcmp(reg_host, "::1"))
      (void)jc_rmi_locatereg_create(reg_port);
    int64_t srv = mgmt_obj("jc/JmxRmiServer");
    mgmt_set_state(srv, c);
    c->server_obj = srv;
    int64_t ep = 0, id = 0;
    c->server_proxy = jc_rmi_jmx_export(srv, 0, "javax/management/remote/rmi/RMIServer", adv, &ep, &id);
    jc_rmi_registry_bind_host(reg_host && *reg_host ? reg_host : "127.0.0.1", reg_port, reg_name, c->server_proxy, 1);
  } else {
    int32_t port = u->port;
    int64_t srv = mgmt_obj("jc/JmxRmiServer");
    mgmt_set_state(srv, c);
    c->server_obj = srv;
    int64_t ep = 0, id = 0;
    c->server_proxy = jc_rmi_jmx_export(srv, port, "javax/management/remote/rmi/RMIServer", adv, &ep, &id);
    c->direct_port = (int32_t)ep;
    c->direct_objid = id;
    char pbuf[64]; snprintf(pbuf, sizeof pbuf, "/stub/%lld", (long long)id);
    int64_t newurl = url_build(mgmt_str("rmi"), mgmt_str(adv), (int32_t)ep, mgmt_str(pbuf));
    if (newurl) c->url = newurl;
  }
  c->active = 1;
  c->next = g_active_cs;
  g_active_cs = c;
}

static void jmx_server_conn_cleanup(jmx_rmi_conn_state *rc) {
  if (!rc) return;
  jmx_mbserver *m = rc->mbs && jmx_local_mbs_is(rc->mbs) ? (jmx_mbserver *)mgmt_state(rc->mbs) : NULL;
  for (jmx_rmi_srv_listener *l = rc->listeners; l; l = l->next) {
    if (l->name && m) {
      jmx_entry *e = mbs_find(m, l->name);
      if (e) {
        jmx_listener_entry **pp = &e->listeners;
        while (*pp) {
          if ((*pp)->listener == l->bridge) { *pp = (*pp)->next; break; }
          pp = &(*pp)->next;
        }
      }
    }
  }
  rc->listeners = NULL;
  rc->closed = 1;
  if (rc->self) jc_rmi_unexport(rc->self, 1);
}

void jc_jmx_connserver_stop(int64_t s) {
  if (!s) jc_throw_null();
  if (!jmx_native_cs_is(s)) {
    (void)mgmt_obj_call(s, "javax/management/remote/JMXConnectorServerMBean", "stop", "()V", 0, NULL);
    return;
  }
  jmx_connserver *c = cs_of(s);
  if (!c->active) { c->active = 0; return; }
  for (jmx_rmi_conn_state *rc = c->conns; rc; rc = rc->next) jmx_server_conn_cleanup(rc);
  if (c->server_obj) jc_rmi_unexport(c->server_obj, 1);
  if (c->jndi_url && c->reg_name)
    jmx_try_unbind(c->reg_host, c->reg_port, c->reg_name);
  c->active = 0;
  jmx_connserver **pp = &g_active_cs;
  while (*pp) {
    if (*pp == c) { *pp = c->next; c->next = NULL; break; }
    pp = &(*pp)->next;
  }
}

static int64_t jmx_server_names_arr(int64_t set) {
  int n = jc_set_size(set);
  int64_t arr = mgmt_array("[Ljava/lang/String;", n);
  int64_t it = jc_set_iterator(set);
  int i = 0;
  while (jc_iter_hasNext(it)) {
    int64_t on = jc_iter_next(it);
    if (i < n) mgmt_aset(arr, i++, jc_jmx_objname_toString(on));
  }
  return arr;
}
static int64_t jmx_server_mbeans_arr(int64_t set) {
  int n = jc_set_size(set);
  int64_t arr = mgmt_array("[Ljava/lang/String;", n * 2);
  int64_t it = jc_set_iterator(set);
  int i = 0;
  while (jc_iter_hasNext(it)) {
    int64_t oi = jc_iter_next(it);
    if (i + 1 < n * 2) {
      mgmt_aset(arr, i++, jc_jmx_objname_toString(jc_jmx_objectinstance_getObjectName(oi)));
      mgmt_aset(arr, i++, jc_jmx_objectinstance_getClassName(oi));
    }
  }
  return arr;
}
static int64_t jmx_wire_value(int64_t v) {
  if (!v) return 0;
  const char *cn = mgmt_class_c(v);
  if (!strcmp(cn, "java/lang/String") || !strcmp(cn, "java/lang/Boolean") ||
      !strcmp(cn, "java/lang/Byte") || !strcmp(cn, "java/lang/Short") ||
      !strcmp(cn, "java/lang/Integer") || !strcmp(cn, "java/lang/Long") ||
      !strcmp(cn, "java/lang/Float") || !strcmp(cn, "java/lang/Double") ||
      !strcmp(cn, "java/lang/Character"))
    return v;
  return jc_obj_toString(v);
}
static int64_t jmx_on_arg(int64_t arg) {
  if (!arg) return 0;
  char *t = mgmt_utf8(arg);
  return t ? on_from_text(t, 1) : 0;
}

static int64_t jmx_server_dispatch(int64_t self, const char *name, const char *desc, int64_t args) {
  (void)desc;
  jmx_connserver *cs = (jmx_connserver *)mgmt_state(self);
  if (!cs) return 0;
  jc_array *ar = (jc_array *)(intptr_t)args;
  int64_t *a = ar ? (int64_t *)ar->data : NULL;
  int ac = ar ? ar->length : 0;
  if (strcmp(name, "getVersion") == 0) return mgmt_str("1.0");
  if (strcmp(name, "newClient") == 0) {
    int64_t o = mgmt_obj("jc/JmxRmiConnection");
    if (!o) return 0;
    jmx_rmi_conn_state *rc = (jmx_rmi_conn_state *)mgmt_salloc(o, sizeof(jmx_rmi_conn_state));
    rc->cs = cs; rc->mbs = cs->mbs; rc->self = o;
    char b[64]; snprintf(b, sizeof b, "%d", ++g_rmi_conn_seq);
    rc->id = mgmt_dup(b);
    rc->next = cs->conns; cs->conns = rc;
    int64_t p = 0, id = 0;
    rc->proxy = jc_rmi_jmx_export(o, 0, "javax/management/remote/rmi/RMIConnection",
                                  cs->adv_host ? cs->adv_host : "127.0.0.1", &p, &id);
    return rc->proxy;
  }
  if (strcmp(name, "toString") == 0) return jc_obj_toString(self);
  return 0;
}

static int64_t jmx_conn_dispatch(int64_t self, const char *name, const char *desc, int64_t args) {
  (void)desc;
  jmx_rmi_conn_state *rc = (jmx_rmi_conn_state *)mgmt_state(self);
  if (!rc) return 0;
  jc_array *ar = (jc_array *)(intptr_t)args;
  int64_t *a = ar ? (int64_t *)ar->data : NULL;
  int ac = ar ? ar->length : 0;
  if (strcmp(name, "getConnectionId") == 0) return mgmt_str(rc->id ? rc->id : "");
  if (strcmp(name, "close") == 0) { jmx_server_conn_cleanup(rc); return 0; }
  if (rc->closed) { mgmt_throw("java/io/IOException", "connection closed"); return 0; }
  if (strcmp(name, "jcGetDefaultDomain") == 0) return jc_jmx_mbs_getDefaultDomain(rc->mbs);
  if (strcmp(name, "jcGetDomains") == 0) return jc_jmx_mbs_getDomains(rc->mbs);
  if (strcmp(name, "jcGetMBeanCount") == 0) return jc_jmx_mbs_getMBeanCount(rc->mbs);
  if (strcmp(name, "jcQueryNames") == 0) {
    int64_t pat = (ac > 0 && a[0]) ? jmx_on_arg(a[0]) : 0;
    return jmx_server_names_arr(jc_jmx_mbs_queryNames(rc->mbs, pat, 0));
  }
  if (strcmp(name, "jcQueryMBeans") == 0) {
    int64_t pat = (ac > 0 && a[0]) ? jmx_on_arg(a[0]) : 0;
    return jmx_server_mbeans_arr(jc_jmx_mbs_queryMBeans(rc->mbs, pat, 0));
  }
  if (strcmp(name, "jcIsRegistered") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    return mgmt_box_bool(jc_jmx_mbs_isRegistered(rc->mbs, on));
  }
  if (strcmp(name, "jcGetObjectInstance") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t oi = jc_jmx_mbs_getObjectInstance(rc->mbs, on);
    int64_t arr = mgmt_array("[Ljava/lang/String;", 2);
    mgmt_aset(arr, 0, jc_jmx_objname_toString(jc_jmx_objectinstance_getObjectName(oi)));
    mgmt_aset(arr, 1, jc_jmx_objectinstance_getClassName(oi));
    return arr;
  }
  if (strcmp(name, "jcGetAttribute") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t v = jc_jmx_mbs_getAttribute(rc->mbs, on, ac > 1 ? a[1] : 0);
    return jmx_wire_value(v);
  }
  if (strcmp(name, "jcGetAttributes") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t list = jc_jmx_mbs_getAttributes(rc->mbs, on, ac > 1 ? a[1] : 0);
    jc_list *l = list ? (jc_list *)(intptr_t)list : NULL;
    int n = l ? l->size : 0;
    int64_t arr = mgmt_array("[Ljava/lang/Object;", n * 2);
    for (int i = 0; i < n; i++) {
      int64_t at = l->elems[i];
      mgmt_aset(arr, i * 2, jc_jmx_attribute_getName(at));
      mgmt_aset(arr, i * 2 + 1, jmx_wire_value(jc_jmx_attribute_getValue(at)));
    }
    return arr;
  }
  if (strcmp(name, "jcSetAttribute") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t at = mgmt_obj("javax/management/Attribute");
    jc_jmx_attribute_init(at, ac > 1 ? a[1] : 0, ac > 2 ? a[2] : 0);
    jc_jmx_mbs_setAttribute(rc->mbs, on, at);
    return 0;
  }
  if (strcmp(name, "jcInvoke") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t v = jc_jmx_mbs_invoke(rc->mbs, on, ac > 1 ? a[1] : 0,
                                  ac > 2 ? a[2] : 0, ac > 3 ? a[3] : 0);
    return jmx_wire_value(v);
  }
  if (strcmp(name, "jcIsInstanceOf") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    return mgmt_box_bool(jc_jmx_mbs_isInstanceOf(rc->mbs, on, ac > 1 ? a[1] : 0));
  }
  if (strcmp(name, "jcUnregisterMBean") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    jc_jmx_mbs_unregister(rc->mbs, on);
    return 0;
  }
  if (strcmp(name, "jcCreateMBean") == 0) {
    int64_t cls = ac > 0 ? a[0] : 0;
    int64_t on = jmx_on_arg(ac > 1 ? a[1] : 0);
    int64_t oi = jc_jmx_mbs_create_args(rc->mbs, cls, on,
                                        ac > 2 ? a[2] : 0, ac > 3 ? a[3] : 0);
    int64_t arr = mgmt_array("[Ljava/lang/String;", 2);
    mgmt_aset(arr, 0, jc_jmx_objname_toString(jc_jmx_objectinstance_getObjectName(oi)));
    mgmt_aset(arr, 1, jc_jmx_objectinstance_getClassName(oi));
    return arr;
  }
  if (strcmp(name, "jcInstantiate") == 0) {
    return jmx_wire_value(jc_jmx_mbs_instantiate_args(rc->mbs, ac > 0 ? a[0] : 0,
                                                      ac > 1 ? a[1] : 0, ac > 2 ? a[2] : 0));
  }
  if (strcmp(name, "jcGetMBeanInfo") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t info = jc_jmx_mbs_getMBeanInfo(rc->mbs, on);
    int64_t arr = mgmt_array("[Ljava/lang/String;", 2);
    mgmt_aset(arr, 0, info ? jc_jmx_mbeaninfo_getClassName(info) : mgmt_str(""));
    mgmt_aset(arr, 1, info ? jc_jmx_mbeaninfo_getDescription(info) : mgmt_str(""));
    return arr;
  }
  if (strcmp(name, "jcAddNotificationListener") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int64_t cb = ac > 1 ? a[1] : 0;
    int64_t bridge = mgmt_obj("jc/JmxRemoteNotifyListener");
    int64_t *st = (int64_t *)mgmt_salloc(bridge, sizeof(int64_t) * 2);
    st[0] = cb;
    st[1] = on ? jc_jmx_objname_toString(on) : mgmt_str("");
    jc_jmx_mbs_addListener(rc->mbs, on, bridge, 0, 0);
    jmx_rmi_srv_listener *l = (jmx_rmi_srv_listener *)GC_MALLOC(sizeof(jmx_rmi_srv_listener));
    memset(l, 0, sizeof *l);
    l->id = ++rc->next_listener_id; l->name = on; l->bridge = bridge;
    l->next = rc->listeners; rc->listeners = l;
    return mgmt_box_int(l->id);
  }
  if (strcmp(name, "jcRemoveNotificationListener") == 0) {
    int64_t on = jmx_on_arg(ac > 0 ? a[0] : 0);
    int id = (ac > 1 && a[1]) ? (int32_t)jc_unbox(a[1]) : 0;
    jmx_rmi_srv_listener **pp = &rc->listeners;
    while (*pp) {
      jmx_rmi_srv_listener *l = *pp;
      if (l->id == id) {
        *pp = l->next;
        jc_jmx_mbs_removeListener(rc->mbs, on ? on : l->name, l->bridge);
        return 0;
      }
      pp = &l->next;
    }
    mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
    return 0;
  }
  if (strcmp(name, "jcHandleNotification") == 0) return 0;
  return 0;
}

int32_t jc_jmx_rmi_dispatch_supported(int64_t obj) {
  if (!obj) return 0;
  const char *cn = mgmt_class_c(obj);
  return !strcmp(cn, "jc/JmxRmiServer") || !strcmp(cn, "jc/JmxRmiConnection") ||
         !strcmp(cn, "jc/JmxRemoteListenerImpl");
}
int64_t jc_jmx_rmi_dispatch(int64_t obj, const char *name, const char *desc, int64_t args) {
  const char *cn = mgmt_class_c(obj);
  if (!strcmp(cn, "jc/JmxRmiServer")) return jmx_server_dispatch(obj, name, desc, args);
  if (!strcmp(cn, "jc/JmxRmiConnection")) return jmx_conn_dispatch(obj, name, desc, args);
  if (!strcmp(cn, "jc/JmxRemoteListenerImpl")) return jmx_remote_callback_dispatch(obj, name, desc, args);
  return 0;
}

typedef struct {
  int64_t url, mbs, id, server;
  jmx_listener_entry *listeners;
  int32_t connected, closed;
} jmx_conn;
static int32_t g_conn_seq;
static jmx_conn *conn_of(int64_t s) {
  if (!s) jc_throw_null();
  return (jmx_conn *)mgmt_state(s);
}
static void conn_notify(int64_t self, jmx_conn *c, const char *type) {
  if (!c->listeners) return;
  int64_t n = mgmt_obj("javax/management/Notification");
  if (!n) return;
  jc_jmx_notif_init(n, mgmt_str(type), self, 0);
  for (jmx_listener_entry *e = c->listeners; e; e = e->next) dispatch_listener(e, n);
}
static int64_t conn_new(int64_t url, int64_t mbs, int32_t connected) {
  int64_t o = mgmt_obj("javax/management/remote/rmi/RMIConnector");
  if (!o) return 0;
  jmx_conn *c = (jmx_conn *)mgmt_salloc(o, sizeof(jmx_conn));
  c->url = url; c->mbs = mbs; c->connected = connected;
  char b[64]; snprintf(b, sizeof b, "%d", ++g_conn_seq);
  c->id = mgmt_str(b);
  return o;
}
void jc_jmx_rmiconnector_init(int64_t s, int64_t url, int64_t env) {
  (void)env;
  int64_t o = conn_new(url, 0, 0);
  if (o) mgmt_set_state(s, mgmt_state(o));
}
void jc_jmx_rmiconnector_init_server(int64_t s, int64_t srv, int64_t env) {
  (void)env;
  int64_t o = conn_new(0, 0, 0);
  if (o) {
    jmx_conn *c = (jmx_conn *)mgmt_state(o);
    c->server = srv;
    mgmt_set_state(s, mgmt_state(o));
  }
}

static int64_t jmx_lookup_rmi_server(int64_t url) {
  jmx_url *u = (jmx_url *)mgmt_state(url);
  char *proto = mgmt_utf8(u->proto);
  char *host = mgmt_utf8(u->host);
  char *path = mgmt_utf8(u->path);
  if (!proto || strcmp(proto, "rmi") != 0) {
    char msg[256]; snprintf(msg, sizeof msg, "Unsupported protocol: %s", proto ? proto : "");
    mgmt_throw("java/net/MalformedURLException", msg);
    return 0;
  }
  if (path && !strncmp(path, "/jndi/rmi://", 12)) {
    int64_t s = mgmt_str(path + 6);
    return jc_rmi_naming_lookup(s);
  }
  if (path && !strncmp(path, "/stub/", 6)) {
    char *end = NULL;
    long long id = strtoll(path + 6, &end, 10);
    if (end && end != path + 6) {
      const char *h = (host && *host) ? host : "127.0.0.1";
      return jc_rmi_jmx_proxy(h, u->port, (int64_t)id, "javax/management/remote/rmi/RMIServer");
    }
  }
  mgmt_throw("java/io/IOException", "unsupported RMI service URL");
  return 0;
}

void jc_jmx_connector_connect_map(int64_t s, int64_t e) {
  if (!s) jc_throw_null();
  if (!jmx_native_conn_is(s)) {
    int64_t a[1] = {e};
    (void)mgmt_obj_call(s, "javax/management/remote/JMXConnector", "connect", "(Ljava/util/Map;)V", 1, a);
    return;
  }
  jmx_conn *c = conn_of(s);
  if (c->connected && !c->closed) return;
  if (c->closed) { mgmt_throw("java/io/IOException", "connector closed"); return; }
  int64_t server = c->server;
  if (!server) {
    if (!c->url) { mgmt_throw("java/io/IOException", "no address"); return; }
    server = jmx_lookup_rmi_server(c->url);
  }
  int64_t a0 = mgmt_array("[Ljava/lang/Object;", 1);
  mgmt_aset(a0, 0, 0);
  int64_t target = jc_rmi_proxy_call(server, "javax/management/remote/rmi/RMIServer", "newClient",
                                     "(Ljava/lang/Object;)Ljavax/management/remote/rmi/RMIConnection;", a0);
  int64_t cid = jc_rmi_proxy_call(target, "javax/management/remote/rmi/RMIConnection",
                                  "getConnectionId", "()Ljava/lang/String;", remote_arg1(0));
  int64_t rc = remote_new(target, s);
  c->mbs = rc;
  if (cid) c->id = cid;
  c->connected = 1; c->closed = 0;
  conn_notify(s, c, "jmx.remote.connection.opened");
}
void jc_jmx_connector_connect(int64_t s) {
  if (!s) jc_throw_null();
  if (!jmx_native_conn_is(s)) {
    (void)mgmt_obj_call(s, "javax/management/remote/JMXConnector", "connect", "()V", 0, NULL);
    return;
  }
  jc_jmx_connector_connect_map(s, 0);
}
int64_t jc_jmx_connector_getConnection(int64_t s) {
  if (!s) jc_throw_null();
  if (!jmx_native_conn_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXConnector", "getMBeanServerConnection", "()Ljavax/management/MBeanServerConnection;", 0, NULL);
  jmx_conn *c = conn_of(s);
  if (!c->connected || c->closed || !c->mbs) { mgmt_throw("java/io/IOException", "not connected"); return 0; }
  return c->mbs;
}
int64_t jc_jmx_connector_getConnection_subject(int64_t s, int64_t sub) {
  if (!jmx_native_conn_is(s)) {
    int64_t a[1] = {sub};
    return mgmt_obj_call(s, "javax/management/remote/JMXConnector", "getMBeanServerConnection", "(Ljavax/security/auth/Subject;)Ljavax/management/MBeanServerConnection;", 1, a);
  }
  (void)sub; return jc_jmx_connector_getConnection(s);
}
int64_t jc_jmx_connector_getConnectionId(int64_t s) {
  if (!jmx_native_conn_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXConnector", "getConnectionId", "()Ljava/lang/String;", 0, NULL);
  jmx_conn *c = conn_of(s);
  if (!c->connected || c->closed) { mgmt_throw("java/io/IOException", "not connected"); return 0; }
  return c->id;
}
void jc_jmx_connector_close(int64_t s) {
  if (!s) jc_throw_null();
  if (!jmx_native_conn_is(s)) { (void)mgmt_obj_call(s, "javax/management/remote/JMXConnector", "close", "()V", 0, NULL); return; }
  jmx_conn *c = conn_of(s);
  if (c->connected && !c->closed) conn_notify(s, c, "jmx.remote.connection.closed");
  if (c->mbs && jmx_remote_is(c->mbs)) remote_mbs_close(remote_of(c->mbs));
  c->connected = 0; c->closed = 1; c->mbs = 0;
}
int64_t jc_jmx_connector_getAddress(int64_t s) {
  if (!jmx_native_conn_is(s)) return mgmt_obj_call(s, "javax/management/remote/JMXAddressable", "getAddress", "()Ljavax/management/remote/JMXServiceURL;", 0, NULL);
  return conn_of(s)->url;
}
int64_t jc_jmx_connector_toString(int64_t s) {
  if (!jmx_native_conn_is(s)) return jc_obj_toString(s);
  jmx_conn *c = conn_of(s);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, mgmt_str("RMIConnector["));
  if (c->url) jc_sb_append_str(sb, jc_jmx_jmxurl_toString(c->url));
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
void jc_jmx_connector_addListener(int64_t s, int64_t l, int64_t f, int64_t h) {
  if (!jmx_native_conn_is(s)) { int64_t a[3] = {l, f, h}; (void)mgmt_obj_call(s, "javax/management/remote/JMXConnector", "addConnectionNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", 3, a); return; }
  if (!l) jc_throw_null();
  jmx_conn *c = conn_of(s);
  for (jmx_listener_entry *e = c->listeners; e; e = e->next) if (e->listener == l && e->filter == f && e->handback == h) return;
  jmx_listener_entry *e = (jmx_listener_entry *)GC_MALLOC(sizeof(jmx_listener_entry));
  e->listener = l; e->filter = f; e->handback = h; e->next = c->listeners; c->listeners = e;
}
void jc_jmx_connector_removeListener(int64_t s, int64_t l) {
  if (!jmx_native_conn_is(s)) { int64_t a[1] = {l}; (void)mgmt_obj_call(s, "javax/management/remote/JMXConnector", "removeConnectionNotificationListener", "(Ljavax/management/NotificationListener;)V", 1, a); return; }
  jmx_conn *c = conn_of(s); jmx_listener_entry **pp = &c->listeners; int rem = 0;
  while (*pp) { if ((*pp)->listener == l) { *pp = (*pp)->next; rem = 1; } else pp = &(*pp)->next; }
  if (!rem) mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
}
void jc_jmx_connector_removeListener_all(int64_t s, int64_t l, int64_t f, int64_t h) {
  if (!jmx_native_conn_is(s)) { int64_t a[3] = {l, f, h}; (void)mgmt_obj_call(s, "javax/management/remote/JMXConnector", "removeConnectionNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", 3, a); return; }
  jmx_conn *c = conn_of(s); jmx_listener_entry **pp = &c->listeners; int rem = 0;
  while (*pp) { jmx_listener_entry *e = *pp; if (e->listener == l && e->filter == f && e->handback == h) { *pp = e->next; rem = 1; } else pp = &e->next; }
  if (!rem) mgmt_throw("javax/management/ListenerNotFoundException", "listener not found");
}
int64_t jc_jmx_connserver_toConnector(int64_t s, int64_t env) {
  if (!jmx_native_cs_is(s)) { int64_t a[1] = {env}; return mgmt_obj_call(s, "javax/management/remote/JMXConnectorServer", "toJMXConnector", "(Ljava/util/Map;)Ljavax/management/remote/JMXConnector;", 1, a); }
  (void)env;
  jmx_connserver *c = cs_of(s);
  return conn_new(c->url, c->mbs, 1);
}
static int64_t jmx_connector_for_url(int64_t url, int64_t env) {
  if (!url) { mgmt_throw("java/lang/NullPointerException", "null serviceURL"); return 0; }
  int64_t e = env ? env : mgmt_map_new();
  int64_t prov = jmx_find_provider(url, e, "ClientProvider", "javax/management/remote/JMXConnectorProvider");
  if (prov) {
    int64_t a[2] = {url, e};
    return mgmt_obj_call(prov, "javax/management/remote/JMXConnectorProvider", "newJMXConnector",
                         "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;)Ljavax/management/remote/JMXConnector;", 2, a);
  }
  char *proto = mgmt_utf8(url_of(url)->proto);
  if (!proto || strcmp(proto, "rmi") != 0) {
    char msg[512]; snprintf(msg, sizeof msg, "Unsupported protocol: %s", proto ? proto : "");
    mgmt_throw("java/net/MalformedURLException", msg);
    return 0;
  }
  return conn_new(url, 0, 0);
}
int64_t jc_jmx_connfactory_new(int64_t url, int64_t env) {
  return jmx_connector_for_url(url, env);
}
int64_t jc_jmx_connfactory_connect_map(int64_t url, int64_t env) {
  int64_t c = jmx_connector_for_url(url, env);
  if (c) jc_jmx_connector_connect_map(c, env);
  return c;
}
int64_t jc_jmx_connfactory_connect_1(int64_t url) {
  return jc_jmx_connfactory_connect_map(url, 0);
}

/* jdk.management.agent */
static int64_t g_agent_addr, g_agent_remote, g_agent_props, g_agent_server;
static int64_t agent_url(const char *host, const char *port) {
  int64_t sb = jc_sb_new(); jc_sb_append_str(sb, mgmt_str("service:jmx:rmi:///jndi/rmi://")); jc_sb_append_str(sb, mgmt_str(host && *host ? host : "localhost"));
  jc_sb_append_char(sb, ':'); jc_sb_append_str(sb, mgmt_str(port && *port ? port : "0")); jc_sb_append_str(sb, mgmt_str("/jmxrmi"));
  int64_t text = jc_sb_to_string(sb), u = mgmt_obj("javax/management/remote/JMXServiceURL"); if (u) jc_jmx_jmxurl_init_str(u, text); return u;
}
static int64_t agent_start_props(int64_t props) {
  (void)props; int64_t en = jc_system_getProperty(mgmt_str("com.sun.management.jmxremote"));
  if (en) { char *e = mgmt_utf8(en); if (e && !strcmp(e, "false")) return 0; }
  int64_t pv = jc_system_getProperty(mgmt_str("com.sun.management.jmxremote.port")); char *port = pv ? mgmt_utf8(pv) : NULL; if (!port || !*port) return 0;
  int64_t hv = jc_system_getProperty(mgmt_str("com.sun.management.jmxremote.host")); char *host = hv ? mgmt_utf8(hv) : NULL;
  int64_t url = agent_url(host, port); if (!url) return 0; int64_t cs = cs_new(url, platform_server(), 0); if (!cs) return 0;
  jc_jmx_connserver_start(cs); g_agent_server = cs; g_agent_addr = jc_jmx_jmxurl_toString(url); return cs;
}
void jc_agent_start(void) { if (g_agent_server && jc_jmx_connserver_isActive(g_agent_server)) return; agent_start_props(0); }
void jc_agent_premain(int64_t a) { (void)a; jc_agent_start(); }
void jc_agent_agentmain(int64_t a) { (void)a; jc_agent_start(); }
int64_t jc_agent_load_props(void) { return jc_system_getProperties(); }
int64_t jc_agent_get_props(void) { if (!g_agent_props) g_agent_props = jc_agent_load_props(); return g_agent_props; }
void jc_agent_noop1(int64_t a) { (void)a; }
void jc_agent_noop2(int64_t a, int64_t b) { (void)a; (void)b; }
int64_t jc_agent_text1(int64_t m) { return m; }
int64_t jc_agent_text2(int64_t m, int64_t p) { (void)p; return m; }
void jc_agent_export(int64_t a) { g_agent_addr = a; }
int64_t jc_agent_import(int32_t p) { (void)p; return g_agent_addr; }
void jc_agent_export_remote(int64_t m) { g_agent_remote = m; }
void jc_agent_unexport_remote(void) { g_agent_remote = 0; }
int64_t jc_agent_import_remote(int32_t p) {
  (void)p; int64_t m = mgmt_map_new(); if (g_agent_remote) { jc_map *src = (jc_map *)(intptr_t)g_agent_remote; for (int32_t i = 0; i < src->size; i++) jc_map_put(m, src->keys[i], src->vals[i]); } return m;
}
static void cfg_init(int64_t self, int64_t err, int64_t params, int64_t cause, int32_t hascause) {
  if (!self) jc_throw_null(); if (hascause && cause) jc_throwable_init_cause(self, err, cause); else jc_throwable_init(self, err);
  *(int64_t *)((char *)(intptr_t)self + 40) = err; *(int64_t *)((char *)(intptr_t)self + 48) = params ? params : mgmt_array("[Ljava/lang/String;", 0);
}
void jc_agent_cfg_init1(int64_t s, int64_t e) { cfg_init(s, e, 0, 0, 0); }
void jc_agent_cfg_init2(int64_t s, int64_t e, int64_t c) { cfg_init(s, e, 0, c, 1); }
void jc_agent_cfg_init3(int64_t s, int64_t e, int64_t p) { cfg_init(s, e, p, 0, 0); }
void jc_agent_cfg_init4(int64_t s, int64_t e, int64_t c, int64_t p) { cfg_init(s, e, p, c, 1); }
int64_t jc_agent_cfg_getError(int64_t s) { return s ? *(int64_t *)((char *)(intptr_t)s + 40) : 0; }
int64_t jc_agent_cfg_getParams(int64_t s) { return s ? *(int64_t *)((char *)(intptr_t)s + 48) : 0; }
int64_t jc_agent_bootstrap_start_local(void) { int64_t url = agent_url("127.0.0.1", "0"), cs = cs_new(url, platform_server(), 0); if (cs) { jc_jmx_connserver_start(cs); g_agent_addr = jc_jmx_jmxurl_toString(url); } return cs; }
int64_t jc_agent_bootstrap_init_props(int64_t h, int64_t p) { (void)h; (void)p; return agent_start_props(p); }
int64_t jc_agent_bootstrap_start_remote(int64_t h, int64_t p) { return jc_agent_bootstrap_init_props(h, p); }
int64_t jc_agent_bootstrap_init(void) { return agent_start_props(0); }
