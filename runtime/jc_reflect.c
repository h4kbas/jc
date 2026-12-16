/* Reflection subset: Class.forName, Method/Constructor.invoke, Field get/set. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_reflect_method {
  const char *name;
  const char *desc;
  void *fn;
  int32_t access;
  int32_t pcount; /* arguments passed through the ABI, receiver included */
  int32_t ctor;
} jc_reflect_method;

typedef struct jc_reflect_field {
  const char *name;
  const char *desc;
  int64_t addr; /* static storage address, or 0 for instance fields */
  int32_t offset;
  int32_t access;
} jc_reflect_field;

typedef struct jc_reflect_class {
  jc_class *cls;
  const jc_reflect_method *methods;
  int32_t mcount;
  const jc_reflect_field *fields;
  int32_t fcount;
  void (*init)(void);
} jc_reflect_class;

typedef struct jc_member {
  int32_t kind; /* 0 method, 1 constructor, 2 field */
  int32_t access;
  int32_t pcount;
  int32_t offset;
  jc_class *cls;
  const char *name;
  const char *desc;
  void *fn;
  int64_t addr;
} jc_member;

static const jc_reflect_class *g_classes;
static int32_t g_count;

void jc_register_reflection(const jc_reflect_class *classes, int32_t count) {
  g_classes = classes;
  g_count = count;
}

/* ensure_class runs the class initialiser like the JVM does on first active
 * use through reflection. The runtime state machine handles superclasses,
 * interfaces and recursive/concurrent requests. */
static void ensure_class(jc_class *k) {
  if (k != NULL) jc_ensure_class(k);
}

static const jc_reflect_class *find_class(jc_class *k) {
  for (int32_t i = 0; i < g_count; i++) {
    if (g_classes[i].cls == k) return &g_classes[i];
  }
  return NULL;
}

/* jc_reflect_call_close invokes a compiled close()V override on obj, walking
 * the class hierarchy like virtual dispatch. It returns 0 when the receiver
 * has no compiled close method so callers can use the runtime fallback. */
int32_t jc_reflect_call_close(int64_t obj) {
  if (obj == 0) return 0;
  jc_class *cls = jc_class_of(obj);
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc == NULL) continue;
    for (int32_t i = 0; i < rc->mcount; i++) {
      const jc_reflect_method *rm = &rc->methods[i];
      if (rm->ctor) continue;
      if (rm->access & 0x0002) continue; /* private */
      if (rm->access & 0x0008) continue; /* static */
      if (strcmp(rm->name, "close") != 0 || strcmp(rm->desc, "()V") != 0) continue;
      if (rm->fn == NULL) continue;
      ((void (*)(int64_t))rm->fn)(obj);
      return 1;
    }
  }
  return 0;
}

static void throw_reflective(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t str_new(const char *b) { return jc_string_from_utf8(b, (int32_t)strlen(b)); }

static char *to_utf8(int64_t s) {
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

static int64_t member_new(const char *cls, jc_member *m) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "reflection metadata is not compiled in");
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_member **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

static jc_member *member_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_member *m = *(jc_member **)((char *)(intptr_t)o + 8);
  if (m == NULL) jc_throw_null();
  return m;
}

static int64_t make_method(const jc_reflect_class *rc, const jc_reflect_method *rm) {
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  m->kind = rm->ctor ? 1 : 0;
  m->access = rm->access;
  m->pcount = rm->pcount;
  m->offset = 0;
  m->cls = rc->cls;
  m->name = rm->name;
  m->desc = rm->desc;
  m->fn = rm->fn;
  m->addr = 0;
  return member_new(rm->ctor ? "java/lang/reflect/Constructor" : "java/lang/reflect/Method", m);
}

static int64_t make_field(const jc_reflect_class *rc, const jc_reflect_field *rf) {
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  m->kind = 2;
  m->access = rf->access;
  m->pcount = 0;
  m->offset = rf->offset;
  m->cls = rc->cls;
  m->name = rf->name;
  m->desc = rf->desc;
  m->fn = NULL;
  m->addr = rf->addr;
  return member_new("java/lang/reflect/Field", m);
}

/* find_method searches the given class (and optionally supers) by name. */
static int64_t find_method(jc_class *cls, const char *name, int32_t nargs, int32_t ctor,
                           int32_t supers) {
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->mcount; i++) {
        const jc_reflect_method *rm = &rc->methods[i];
        if (rm->ctor != ctor) continue;
        if (strcmp(rm->name, name) != 0) continue;
        if (nargs >= 0) {
          int32_t want = (rm->access & 0x0008) ? rm->pcount : rm->pcount - 1;
          if (want != nargs) continue;
        }
        return make_method(rc, rm);
      }
    }
    if (!supers) break;
  }
  return 0;
}

static int64_t find_field(jc_class *cls, const char *name, int32_t supers) {
  for (jc_class *c = cls; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->fcount; i++) {
        const jc_reflect_field *rf = &rc->fields[i];
        if (strcmp(rf->name, name) == 0) return make_field(rc, rf);
      }
    }
    if (!supers) break;
  }
  return 0;
}

static int64_t reflect_forName_impl(int64_t name, int32_t initialize) {
  if (name == 0) jc_throw_null();
  char *src = to_utf8(name);
  size_t n = strlen(src);
  char *buf = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) buf[i] = src[i] == '.' ? '/' : src[i];
  buf[n] = '\0';
  jc_class *k = jc_class_for_name(buf);
  if (k == NULL) {
    char msg[256];
    snprintf(msg, sizeof msg, "%s", src);
    throw_reflective("java/lang/ClassNotFoundException", msg);
  }
  if (initialize) ensure_class(k);
  return (int64_t)(intptr_t)k;
}

int64_t jc_reflect_forName(int64_t name) {
  return reflect_forName_impl(name, 1);
}

int64_t jc_reflect_forName_init(int64_t name, int32_t initialize, int64_t loader) {
  (void)loader;
  return reflect_forName_impl(name, initialize);
}

/* array_length returns the length of a Class[]/Object[] or 0 for null. */
static int32_t array_length(int64_t arr) {
  if (arr == 0) return 0;
  return ((jc_array *)(intptr_t)arr)->length;
}

int64_t jc_reflect_getDeclaredMethod(int64_t cls, int64_t name, int64_t params) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t m = find_method((jc_class *)(intptr_t)cls, to_utf8(name), array_length(params), 0, 0);
  if (m == 0) throw_reflective("java/lang/NoSuchMethodException", to_utf8(name));
  return m;
}

int64_t jc_reflect_getMethod(int64_t cls, int64_t name, int64_t params) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t m = find_method((jc_class *)(intptr_t)cls, to_utf8(name), array_length(params), 0, 1);
  if (m == 0) throw_reflective("java/lang/NoSuchMethodException", to_utf8(name));
  return m;
}

int64_t jc_reflect_getDeclaredConstructor(int64_t cls, int64_t params) {
  if (cls == 0) jc_throw_null();
  int64_t m = find_method((jc_class *)(intptr_t)cls, "<init>", array_length(params), 1, 0);
  if (m == 0) throw_reflective("java/lang/NoSuchMethodException", "<init>");
  return m;
}

static int64_t member_array(const char *arrCls, int64_t *items, int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name(arrCls), n, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) slots[i] = items[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_reflect_getDeclaredMethods(int64_t cls) {
  if (cls == 0) jc_throw_null();
  const jc_reflect_class *rc = find_class((jc_class *)(intptr_t)cls);
  if (rc == NULL) return member_array("[Ljava/lang/reflect/Method;", NULL, 0);
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(rc->mcount > 0 ? rc->mcount : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    if (rc->methods[i].ctor) continue;
    items[n++] = make_method(rc, &rc->methods[i]);
  }
  return member_array("[Ljava/lang/reflect/Method;", items, n);
}

int64_t jc_reflect_getDeclaredFields(int64_t cls) {
  if (cls == 0) jc_throw_null();
  const jc_reflect_class *rc = find_class((jc_class *)(intptr_t)cls);
  if (rc == NULL) return member_array("[Ljava/lang/reflect/Field;", NULL, 0);
  int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(rc->fcount > 0 ? rc->fcount : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < rc->fcount; i++) items[n++] = make_field(rc, &rc->fields[i]);
  return member_array("[Ljava/lang/reflect/Field;", items, n);
}

/* ------------------------------------------------------- conversions */

static jc_class *box_class_for(char t) {
  switch (t) {
    case 'Z': return jc_class_for_name("java/lang/Boolean");
    case 'B': return jc_class_for_name("java/lang/Byte");
    case 'C': return jc_class_for_name("java/lang/Character");
    case 'S': return jc_class_for_name("java/lang/Short");
    case 'I': return jc_class_for_name("java/lang/Integer");
    case 'J': return jc_class_for_name("java/lang/Long");
    case 'F': return jc_class_for_name("java/lang/Float");
    case 'D': return jc_class_for_name("java/lang/Double");
  }
  return NULL;
}

/* Primitive Class objects ("int", "long", ...) used by reflection. */
static jc_class *prim_class_for(char t) {
  switch (t) {
    case 'Z': return jc_class_for_name("boolean");
    case 'B': return jc_class_for_name("byte");
    case 'C': return jc_class_for_name("char");
    case 'S': return jc_class_for_name("short");
    case 'I': return jc_class_for_name("int");
    case 'J': return jc_class_for_name("long");
    case 'F': return jc_class_for_name("float");
    case 'D': return jc_class_for_name("double");
    case 'V': return jc_class_for_name("void");
  }
  return NULL;
}

static jc_class *class_for_desc(const char *d) {
  if (d == NULL || *d == 0) return NULL;
  if (*d == 'L') {
    char buf[256];
    size_t n = 0;
    d++;
    while (*d != 0 && *d != ';' && n + 1 < sizeof buf) buf[n++] = *d++;
    buf[n] = 0;
    return jc_class_for_name(buf);
  }
  if (*d == '[') return jc_class_for_name(d);
  return prim_class_for(*d);
}

/* next_param_type yields the erased kind ('L' for any reference) and advances. */
static char next_param_type(const char **p) {
  const char *s = *p;
  while (*s == '[') {
    /* arrays are reference values at the ABI level */
    s++;
    while (*s == '[') s++;
    if (*s == 'L') {
      while (*s != '\0' && *s != ';') s++;
      if (*s == ';') s++;
    } else if (*s != '\0') {
      s++;
    }
    *p = s;
    return 'L';
  }
  char c = *s;
  if (c == '\0') {
    *p = s;
    return '\0';
  }
  if (c == 'L') {
    while (*s != '\0' && *s != ';') s++;
    if (*s == ';') s++;
    *p = s;
    return 'L';
  }
  *p = s + 1;
  return c;
}

static int64_t arg_to_raw(char kind, int64_t obj) {
  if (kind == 'L') return obj;
  if (obj == 0) jc_throw_null();
  return jc_unbox(obj);
}

static int64_t raw_to_boxed(char kind, int64_t raw) {
  if (kind == 'L') return raw;
  if (kind == 'V') return 0;
  jc_class *k = box_class_for(kind);
  if (k == NULL) return raw;
  return jc_box(k, raw);
}

typedef int64_t (*Fn8)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);

static int64_t call_member(jc_member *m, int64_t *argv, int32_t n) {
  if (m->fn == NULL) {
    throw_reflective("java/lang/UnsupportedOperationException", "method body is not compiled");
    return 0;
  }
  if (n > 8) {
    throw_reflective("java/lang/UnsupportedOperationException", "more than 8 reflective arguments");
    return 0;
  }
  int64_t a[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  for (int32_t i = 0; i < n; i++) a[i] = argv[i];
  Fn8 f = (Fn8)m->fn;
  return f(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
}

/* build_args converts the Object[] arguments for a member call. */
static int32_t build_args(jc_member *m, int64_t args, int64_t receiver, int64_t *argv) {
  int32_t n = 0;
  if (!(m->access & 0x0008) && m->kind != 2) argv[n++] = receiver;
  const char *desc = m->desc;
  const char *p = strchr(desc, '(');
  if (p == NULL) return n;
  p++;
  int32_t argc = array_length(args);
  int64_t *slots = args == 0 ? NULL : (int64_t *)((jc_array *)(intptr_t)args)->data;
  int32_t i = 0;
  while (*p != ')' && *p != '\0') {
    char kind = next_param_type(&p);
    int64_t v = (i < argc && slots != NULL) ? slots[i] : 0;
    argv[n++] = arg_to_raw(kind, v);
    i++;
  }
  return n;
}

static char return_kind(jc_member *m) {
  const char *p = strchr(m->desc, ')');
  if (p == NULL) return 'V';
  p++;
  if (*p == '[') return 'L';
  if (*p == 'L') return 'L';
  return *p;
}

int64_t jc_reflect_method_invoke(int64_t method, int64_t receiver, int64_t args) {
  jc_member *m = member_of(method);
  if (m->kind != 0) throw_reflective("java/lang/IllegalArgumentException", "not a method");
  if (m->access & 0x0008) ensure_class(m->cls);
  int64_t argv[8];
  int32_t n = build_args(m, args, receiver, argv);
  int64_t raw = call_member(m, argv, n);
  return raw_to_boxed(return_kind(m), raw);
}

int64_t jc_reflect_constructor_newInstance(int64_t ctor, int64_t args) {
  jc_member *m = member_of(ctor);
  if (m->kind != 1) throw_reflective("java/lang/IllegalArgumentException", "not a constructor");
  ensure_class(m->cls);
  jc_object *obj = (jc_object *)jc_alloc(m->cls);
  int64_t argv[8];
  int32_t n = 0;
  argv[n++] = (int64_t)(intptr_t)obj;
  const char *p = strchr(m->desc, '(');
  if (p != NULL) p++;
  int32_t argc = array_length(args);
  int64_t *slots = args == 0 ? NULL : (int64_t *)((jc_array *)(intptr_t)args)->data;
  int32_t i = 0;
  while (p != NULL && *p != ')' && *p != '\0') {
    char kind = next_param_type(&p);
    int64_t v = (i < argc && slots != NULL) ? slots[i] : 0;
    argv[n++] = arg_to_raw(kind, v);
    i++;
  }
  call_member(m, argv, n);
  return (int64_t)(intptr_t)obj;
}

int64_t jc_reflect_class_newInstance(int64_t cls) {
  if (cls == 0) jc_throw_null();
  int64_t ctor = find_method((jc_class *)(intptr_t)cls, "<init>", 0, 1, 0);
  if (ctor == 0) throw_reflective("java/lang/InstantiationException", "no no-arg constructor");
  return jc_reflect_constructor_newInstance(ctor, 0);
}

int64_t jc_reflect_field_get(int64_t field, int64_t receiver) {
  jc_member *m = member_of(field);
  if (m->kind != 2) throw_reflective("java/lang/IllegalArgumentException", "not a field");
  int64_t raw;
  if (m->access & 0x0008) {
    ensure_class(m->cls);
    raw = *(int64_t *)(intptr_t)m->addr;
  } else {
    if (receiver == 0) jc_throw_null();
    raw = *(int64_t *)((char *)(intptr_t)receiver + m->offset);
  }
  const char *d = m->desc;
  if (d[0] == '[' || d[0] == 'L') return raw;
  return raw_to_boxed(d[0], raw);
}

void jc_reflect_field_set(int64_t field, int64_t receiver, int64_t value) {
  jc_member *m = member_of(field);
  if (m->kind != 2) throw_reflective("java/lang/IllegalArgumentException", "not a field");
  const char *d = m->desc;
  char kind = (d[0] == '[' || d[0] == 'L') ? 'L' : d[0];
  int64_t raw = arg_to_raw(kind, value);
  if (m->access & 0x0008) {
    ensure_class(m->cls);
    *(int64_t *)(intptr_t)m->addr = raw;
  } else {
    if (receiver == 0) jc_throw_null();
    *(int64_t *)((char *)(intptr_t)receiver + m->offset) = raw;
  }
}

static int64_t class_simple_name(jc_class *k) {
  const char *name = k->name;
  const char *base = strrchr(name, '/');
  base = base == NULL ? name : base + 1;
  const char *dollar = strrchr(base, '$');
  if (dollar != NULL) base = dollar + 1;
  return str_new(base);
}

int64_t jc_member_class(int64_t member) {
  return (int64_t)(intptr_t)member_of(member)->cls;
}

int32_t jc_member_kind(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind == 2) return 2; /* field */
  return 1;                   /* method or constructor */
}

const char *jc_member_name_c(int64_t member) { return member_of(member)->name; }

int64_t jc_reflect_member_name(int64_t member) {
  jc_member *m = member_of(member);
  if (m->kind == 1) return class_simple_name(m->cls);
  return str_new(m->name);
}
int32_t jc_reflect_member_modifiers(int64_t member) { return member_of(member)->access; }

int64_t jc_reflect_member_type(int64_t member) {
  jc_member *m = member_of(member);
  const char *d = m->desc;
  const char *paren = strchr(d, ')');
  if (paren != NULL) d = paren + 1;
  jc_class *k = class_for_desc(d);
  return k == NULL ? 0 : (int64_t)(intptr_t)k;
}

int64_t jc_reflect_member_params(int64_t member) {
  jc_member *m = member_of(member);
  const char *d = strchr(m->desc, '(');
  int32_t count = 0;
  if (d != NULL) {
    const char *p = d + 1;
    while (*p != 0 && *p != ')') {
      while (*p == '[') p++;
      if (*p == 'L') {
        while (*p != 0 && *p != ';') p++;
        if (*p == ';') p++;
      } else if (*p != 0) {
        p++;
      }
      count++;
    }
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Class;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t i = 0;
  if (d != NULL) {
    const char *p = d + 1;
    while (*p != 0 && *p != ')') {
      const char *start = p;
      while (*p == '[') p++;
      if (*p == 'L') {
        while (*p != 0 && *p != ';') p++;
        if (*p == ';') p++;
      } else if (*p != 0) {
        p++;
      }
      char buf[256];
      int32_t n = (int32_t)(p - start);
      if (n > 255) n = 255;
      for (int32_t j = 0; j < n; j++) buf[j] = start[j];
      buf[n] = 0;
      jc_class *k = class_for_desc(buf);
      *(int64_t *)(a->data + (size_t)i * 8) = k == NULL ? 0 : (int64_t)(intptr_t)k;
      i++;
    }
  }
  return arr;
}

int32_t jc_reflect_member_param_count(int64_t member) {
  jc_member *m = member_of(member);
  const char *d = strchr(m->desc, '(');
  int32_t count = 0;
  if (d == NULL) return 0;
  for (const char *p = d + 1; *p != 0 && *p != ')'; count++) {
    while (*p == '[') p++;
    if (*p == 'L') {
      while (*p != 0 && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p != 0) {
      p++;
    }
  }
  return count;
}

int32_t jc_class_isPrimitive(int64_t cls) {
  if (cls == 0) return 0;
  const char *n = ((jc_class *)(intptr_t)cls)->name;
  return strcmp(n, "boolean") == 0 || strcmp(n, "byte") == 0 || strcmp(n, "char") == 0 ||
         strcmp(n, "short") == 0 || strcmp(n, "int") == 0 || strcmp(n, "long") == 0 ||
         strcmp(n, "float") == 0 || strcmp(n, "double") == 0 || strcmp(n, "void") == 0;
}

int64_t jc_array_newInstance(int64_t cls, int32_t len) {
  if (cls == 0) jc_throw_null();
  const char *n = ((jc_class *)(intptr_t)cls)->name;
  int32_t size = 8;
  if (n[0] == '[') {
    switch (n[1]) {
      case 'Z': case 'B': size = 1; break;
      case 'C': case 'S': size = 2; break;
      case 'I': case 'F': size = 4; break;
      default: size = 8; break;
    }
  } else if (strcmp(n, "boolean") == 0 || strcmp(n, "byte") == 0) {
    size = 1;
  } else if (strcmp(n, "char") == 0 || strcmp(n, "short") == 0) {
    size = 2;
  } else if (strcmp(n, "int") == 0 || strcmp(n, "float") == 0) {
    size = 4;
  }
  char arrName[300];
  char prim = 0;
  if (strcmp(n, "boolean") == 0) prim = 'Z';
  else if (strcmp(n, "byte") == 0) prim = 'B';
  else if (strcmp(n, "char") == 0) prim = 'C';
  else if (strcmp(n, "short") == 0) prim = 'S';
  else if (strcmp(n, "int") == 0) prim = 'I';
  else if (strcmp(n, "long") == 0) prim = 'J';
  else if (strcmp(n, "float") == 0) prim = 'F';
  else if (strcmp(n, "double") == 0) prim = 'D';
  if (n[0] == '[') {
    snprintf(arrName, sizeof arrName, "[%s", n);
  } else if (prim != 0) {
    snprintf(arrName, sizeof arrName, "[%c", prim);
  } else {
    snprintf(arrName, sizeof arrName, "[L%s;", n);
  }
  jc_class *arrk = jc_class_for_name(arrName);
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  return (int64_t)(intptr_t)jc_newarray(arrk, len, size);
}

int64_t jc_array_get(int64_t arr, int32_t idx) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  const char *n = a->klass != NULL ? a->klass->name : "[Ljava/lang/Object;";
  char t = n[0] == '[' ? n[1] : 'L';
  int32_t kind = 5;
  switch (t) {
    case 'Z': kind = 0; break;
    case 'C': kind = 1; break;
    case 'S': kind = 2; break;
    case 'I': kind = 3; break;
    case 'J': kind = 4; break;
    case 'F': kind = 6; break;
    case 'D': kind = 7; break;
    default: return jc_arr_load(a, idx, 5);
  }
  int64_t raw = jc_arr_load(a, idx, kind);
  jc_class *box = box_class_for(t);
  return box == NULL ? raw : jc_box(box, raw);
}

void jc_array_set(int64_t arr, int32_t idx, int64_t v) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  const char *n = a->klass != NULL ? a->klass->name : "[Ljava/lang/Object;";
  char t = n[0] == '[' ? n[1] : 'L';
  int32_t kind = 5;
  switch (t) {
    case 'Z': kind = 0; break;
    case 'C': kind = 1; break;
    case 'S': kind = 2; break;
    case 'I': kind = 3; break;
    case 'J': kind = 4; break;
    case 'F': kind = 6; break;
    case 'D': kind = 7; break;
    default:
      jc_arr_store(a, idx, v, 5);
      return;
  }
  jc_arr_store(a, idx, jc_unbox(v), kind);
}

int64_t jc_class_getSimpleName(int64_t cls) {
  if (cls == 0) jc_throw_null();
  const char *name = ((jc_class *)(intptr_t)cls)->name;
  const char *base = strrchr(name, '/');
  base = base == NULL ? name : base + 1;
  const char *dollar = strrchr(base, '$');
  if (dollar != NULL) base = dollar + 1;
  return str_new(base);
}

int64_t jc_reflect_getDeclaredField(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t f = find_field((jc_class *)(intptr_t)cls, to_utf8(name), 0);
  if (f == 0) throw_reflective("java/lang/NoSuchFieldException", to_utf8(name));
  return f;
}

int64_t jc_reflect_getField(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  int64_t f = find_field((jc_class *)(intptr_t)cls, to_utf8(name), 1);
  if (f == 0) throw_reflective("java/lang/NoSuchFieldException", to_utf8(name));
  return f;
}

int32_t jc_reflect_field_int(int64_t field, int64_t receiver) {
  return (int32_t)jc_unbox(jc_reflect_field_get(field, receiver));
}

int64_t jc_reflect_field_long(int64_t field, int64_t receiver) {
  return jc_unbox(jc_reflect_field_get(field, receiver));
}

int32_t jc_reflect_field_bool(int64_t field, int64_t receiver) {
  return (int32_t)jc_unbox(jc_reflect_field_get(field, receiver));
}

void jc_reflect_field_set_int(int64_t field, int64_t receiver, int32_t v) {
  jc_reflect_field_set(field, receiver, jc_box(jc_class_for_name("java/lang/Integer"), v));
}

void jc_reflect_field_set_long(int64_t field, int64_t receiver, int64_t v) {
  jc_reflect_field_set(field, receiver, jc_box(jc_class_for_name("java/lang/Long"), v));
}

void jc_reflect_field_set_bool(int64_t field, int64_t receiver, int32_t v) {
  jc_reflect_field_set(field, receiver, jc_box(jc_class_for_name("java/lang/Boolean"), v));
}

int32_t jc_modifier_isPrivate(int32_t m) { return (m & 0x0002) != 0; }
int32_t jc_modifier_isProtected(int32_t m) { return (m & 0x0004) != 0; }
int32_t jc_modifier_isFinal(int32_t m) { return (m & 0x0010) != 0; }
int32_t jc_modifier_isSynchronized(int32_t m) { return (m & 0x0020) != 0; }
int32_t jc_modifier_isVolatile(int32_t m) { return (m & 0x0040) != 0; }
int32_t jc_modifier_isNative(int32_t m) { return (m & 0x0100) != 0; }
int32_t jc_modifier_isInterface(int32_t m) { return (m & 0x0200) != 0; }
int32_t jc_modifier_isAbstract(int32_t m) { return (m & 0x0400) != 0; }

/* Enumerate the static enum-constant fields of a compiled enum class in
 * ordinal order. Returns the total number of constants; when out is non-NULL
 * writes up to max of them. Used by EnumMap/EnumSet. */
int32_t jc_reflect_enum_constants(jc_class *k, int64_t *out, int32_t max) {
  if (k == NULL) return 0;
  ensure_class(k);
  const jc_reflect_class *rc = find_class(k);
  if (rc == NULL) return 0;
  char desc[512];
  int n = snprintf(desc, sizeof desc, "L%s;", k->name);
  int32_t count = 0;
  for (int32_t i = 0; i < rc->fcount; i++) {
    const jc_reflect_field *rf = &rc->fields[i];
    if ((rf->access & 0x0008) == 0) continue;
    if (strncmp(rf->desc, desc, (size_t)n + 1) != 0) continue;
    int64_t v = *(int64_t *)(intptr_t)rf->addr;
    if (v == 0) continue;
    if (out != NULL && count < max) out[count] = v;
    count++;
  }
  if (out != NULL && count > 1) {
    int32_t lim = count < max ? count : max;
    for (int32_t i = 1; i < lim; i++) {
      int64_t key = out[i];
      int32_t ko = jc_enum_ordinal(key);
      int32_t j = i - 1;
      while (j >= 0 && jc_enum_ordinal(out[j]) > ko) {
        out[j + 1] = out[j];
        j--;
      }
      out[j + 1] = key;
    }
  }
  return count;
}

/* Call an instance boolean method on a compiled class by name when present.
 * Returns 0 when no matching method was compiled. */
int32_t jc_reflect_call_bool_method(jc_class *k, const char *name, int64_t receiver, int64_t arg) {
  if (k == NULL) return 0;
  const jc_reflect_class *rc = find_class(k);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (rm->ctor) continue;
    if (strcmp(rm->name, name) != 0) continue;
    if (rm->fn == NULL) continue;
    int64_t r = ((int64_t (*)(int64_t, int64_t))rm->fn)(receiver, arg);
    return r != 0;
  }
  return 0;
}

int32_t jc_reflect_has_instance_method(jc_class *k, const char *name) {
  if (k == NULL) return 0;
  const jc_reflect_class *rc = find_class(k);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (!rm->ctor && strcmp(rm->name, name) == 0) return 1;
  }
  return 0;
}

/* Reflection helpers used by the object serialization runtime. */
static void *lookup_method_fn(jc_class *start, const char *name, const char *desc,
                              int32_t supers, int32_t allow_ctor) {
  for (jc_class *c = start; c != NULL; c = c->super) {
    const jc_reflect_class *rc = find_class(c);
    if (rc != NULL) {
      for (int32_t i = 0; i < rc->mcount; i++) {
        const jc_reflect_method *rm = &rc->methods[i];
        if (!allow_ctor && rm->ctor) continue;
        if (rm->access & 0x0008) continue; /* static */
        if (c != start && (rm->access & 0x0002)) continue; /* private not inherited */
        if (strcmp(rm->name, name) != 0 || strcmp(rm->desc, desc) != 0) continue;
        if (rm->fn == NULL) continue;
        return rm->fn;
      }
    }
    if (!supers) break;
  }
  return NULL;
}

int32_t jc_reflect_call_void1_on(jc_class *cls, int64_t obj, const char *name,
                                 const char *desc, int64_t arg) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 0, 0);
  if (fn == NULL) return 0;
  ((void (*)(int64_t, int64_t))fn)(obj, arg);
  return 1;
}

int32_t jc_reflect_call_obj0(jc_class *cls, int64_t obj, const char *name,
                             const char *desc, int64_t *out) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 1, 0);
  if (fn == NULL) return 0;
  int64_t v = ((int64_t (*)(int64_t))fn)(obj);
  if (out != NULL) *out = v;
  return 1;
}

int32_t jc_reflect_call_obj1_on(jc_class *cls, int64_t obj, const char *name,
                                const char *desc, int64_t arg, int64_t *out) {
  if (cls == NULL || obj == 0) return 0;
  void *fn = lookup_method_fn(cls, name, desc, 1, 0);
  if (fn == NULL) return 0;
  int64_t v = ((int64_t (*)(int64_t, int64_t))fn)(obj, arg);
  if (out != NULL) *out = v;
  return 1;
}

int32_t jc_reflect_has_method(jc_class *cls, const char *name, const char *desc,
                              int32_t supers) {
  if (cls == NULL) return 0;
  return lookup_method_fn(cls, name, desc, supers, 0) != NULL;
}

int32_t jc_reflect_static_field_value(jc_class *cls, const char *name,
                                      const char *desc, int64_t *out) {
  if (cls == NULL || name == NULL) return 0;
  ensure_class(cls);
  const jc_reflect_class *rc = find_class(cls);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->fcount; i++) {
    const jc_reflect_field *rf = &rc->fields[i];
    if ((rf->access & 0x0008) == 0) continue;
    if (rf->addr == 0) continue;
    if (strcmp(rf->name, name) != 0) continue;
    if (desc != NULL && strcmp(rf->desc, desc) != 0) continue;
    if (out != NULL) *out = *(int64_t *)(intptr_t)rf->addr;
    return 1;
  }
  return 0;
}

int32_t jc_reflect_new_instance_noarg(jc_class *cls, int64_t *out) {
  if (cls == NULL) return 0;
  jc_ensure_class(cls);
  void *fn = lookup_method_fn(cls, "<init>", "()V", 0, 1);
  if (fn == NULL) return 0;
  void *obj = jc_alloc(cls);
  ((void (*)(int64_t))fn)((int64_t)(intptr_t)obj);
  if (out != NULL) *out = (int64_t)(intptr_t)obj;
  return 1;
}

/* Invoke an accessible no-arg constructor declared directly on cls using an
 * already-allocated receiver. Used by deserialization to initialize the first
 * non-serializable superclass of a deserialized object. */
int32_t jc_reflect_call_ctor_noarg_on(jc_class *cls, int64_t obj) {
  if (cls == NULL || obj == 0) return 0;
  jc_ensure_class(cls);
  const jc_reflect_class *rc = find_class(cls);
  if (rc == NULL) return 0;
  for (int32_t i = 0; i < rc->mcount; i++) {
    const jc_reflect_method *rm = &rc->methods[i];
    if (!rm->ctor || rm->fn == NULL) continue;
    if (rm->access & (0x0002 | 0x0008)) continue; /* private or static */
    if (strcmp(rm->name, "<init>") != 0 || strcmp(rm->desc, "()V") != 0) continue;
    ((void (*)(int64_t))rm->fn)(obj);
    return 1;
  }
  return 0;
}
