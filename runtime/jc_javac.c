/* java.compiler / javax.tools / annotation-processing runtime support.
   The native runtime delegates actual Java compilation and annotation
   processing to the host JDK's javac, while providing the javax.tools,
   javax.annotation.processing and javax.lang.model APIs in-process. */
#include "jc.h"
#include "jc_javac_internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#define JC_ACCESS X_OK
#else
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#define JC_ACCESS 0
#define mkdir(p, m) _mkdir(p)
#endif

void jc_tool_noop(int64_t o) { (void)o; }
static int64_t tool_str_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t tool_str_cstr(const char *b) { return tool_str_new(b, (int32_t)strlen(b)); }

static char *tool_dup_c(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *tool_to_utf8(int64_t s) {
  if (s == 0) return NULL;
  if (jc_class_of(s) != NULL && strcmp(jc_class_of(s)->name, "jc/NameImpl") == 0) {
    s = *(int64_t *)((char *)(intptr_t)s + 8);
    if (s == 0) return tool_dup_c("");
  } else if (jc_class_of(s) != NULL && strcmp(jc_class_of(s)->name, "java/lang/String") != 0) {
    s = jc_obj_toString(s);
    if (s == 0) return NULL;
  }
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

static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void throw_exc(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int class_extends(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

static int ci_eq(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *b) {
    if (*a >= 'A' && *a <= 'Z') a += 0; /* keep simple ASCII fold */
    char ca = *a, cb = *b;
    if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
    if (ca != cb) return 0;
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

/* --------------------------------------------------------- dynamic lists */


static void sl_push(strlist *l, char *s) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 8;
    char **nv = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
    if (l->n > 0) memcpy(nv, l->v, sizeof(char *) * (size_t)l->n);
    l->v = nv;
    l->cap = cap;
  }
  l->v[l->n++] = s;
}

static void sl_push_c(strlist *l, const char *s) { sl_push(l, tool_dup_c(s ? s : "")); }


static void ol_push(objlist *l, int64_t o) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 8;
    int64_t *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (l->n > 0) memcpy(nv, l->v, sizeof(int64_t) * (size_t)l->n);
    l->v = nv;
    l->cap = cap;
  }
  l->v[l->n++] = o;
}

/* ------------------------------------------------------- virtual dispatch */

static int32_t call_i32_0(int64_t o, void *fn) {
  return ((int32_t (*)(int64_t))fn)(o);
}
static int32_t call_i32_1(int64_t o, void *fn, int64_t a) {
  return ((int32_t (*)(int64_t, int64_t))fn)(o, a);
}
static int64_t call_i64_0(int64_t o, void *fn) {
  return ((int64_t (*)(int64_t))fn)(o);
}
static int64_t call_i64_1(int64_t o, void *fn, int64_t a) {
  return ((int64_t (*)(int64_t, int64_t))fn)(o, a);
}
static int64_t call_i64_2(int64_t o, void *fn, int64_t a, int64_t b) {
  return ((int64_t (*)(int64_t, int64_t, int64_t))fn)(o, a, b);
}
static int64_t call_i64_3(int64_t o, void *fn, int64_t a, int64_t b, int64_t c) {
  return ((int64_t (*)(int64_t, int64_t, int64_t, int64_t))fn)(o, a, b, c);
}
static int64_t call_i64_4(int64_t o, void *fn, int64_t a, int64_t b, int64_t c, int64_t d) {
  return ((int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t))fn)(o, a, b, c, d);
}

static int64_t iterable_iterator(int64_t obj) {
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  void *fn = jc_reflect_method_fn(k, "iterator", "()Ljava/util/Iterator;");
  if (fn) return call_i64_0(obj, fn);
  jc_class *iface = jc_class_for_name("java/lang/Iterable");
  if (iface != NULL) {
    void *p = jc_itab_lookup_opt(k, iface, "iterator", "()Ljava/util/Iterator;");
    if (p) return ((int64_t (*)(int64_t))p)(obj);
  }
  return 0;
}

static int iter_has_next(int64_t it) {
  if (it == 0) return 0;
  jc_class *k = jc_class_of(it);
  void *fn = jc_reflect_method_fn(k, "hasNext", "()Z");
  if (fn) return call_i32_0(it, fn) != 0;
  return jc_iter_hasNext(it) != 0;
}

static int64_t iter_next(int64_t it) {
  if (it == 0) return 0;
  jc_class *k = jc_class_of(it);
  void *fn = jc_reflect_method_fn(k, "next", "()Ljava/lang/Object;");
  if (fn) return call_i64_0(it, fn);
  return jc_iter_next(it);
}

static void read_iterable_objs(int64_t iterable, objlist *out) {
  if (iterable == 0) return;
  int64_t it = iterable_iterator(iterable);
  if (it == 0) return;
  while (iter_has_next(it)) ol_push(out, iter_next(it));
}

static void read_iterable_strings(int64_t iterable, strlist *out) {
  objlist objs = {0};
  read_iterable_objs(iterable, &objs);
  for (int i = 0; i < objs.n; i++) sl_push(out, tool_to_utf8(objs.v[i]));
}

static void read_string_array(int64_t arr, strlist *out) {
  if (arr == 0) return;
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) sl_push(out, tool_to_utf8(slots[i]));
}

/* --------------------------------------------------------------- helpers */

static void write_all_int(int64_t out, const uint8_t *p, int32_t n) {
  if (out == 0 || n <= 0) return;
  jc_class *k = jc_class_of(out);
  void *fn = jc_reflect_method_fn(k, "write", "([B)V");
  if (fn != 0) {
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
    memcpy(a->data, p, (size_t)n);
    ((void (*)(int64_t, int64_t))fn)(out, (int64_t)(intptr_t)a);
    return;
  }
  fn = jc_reflect_method_fn(k, "write", "([BII)V");
  if (fn != 0) {
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
    memcpy(a->data, p, (size_t)n);
    ((void (*)(int64_t, int64_t, int64_t, int64_t))fn)(out, (int64_t)(intptr_t)a, 0, n);
    return;
  }
  fn = jc_reflect_method_fn(k, "write", "(I)V");
  if (fn != 0) {
    for (int32_t i = 0; i < n; i++)
      ((void (*)(int64_t, int64_t))fn)(out, (int64_t)p[i]);
    return;
  }
  jc_out_write_bytes_any(out, p, n);
}

static void write_all_text(int64_t writer, const char *p, int32_t n) {
  if (writer == 0) return;
  if (n < 0) n = (int32_t)strlen(p);
  jc_class *k = jc_class_of(writer);
  void *fn = jc_reflect_method_fn(k, "write", "(Ljava/lang/String;)V");
  if (fn != 0) {
    int64_t s = tool_str_new(p, n);
    ((void (*)(int64_t, int64_t))fn)(writer, s);
    return;
  }
  fn = jc_reflect_method_fn(k, "write", "([CII)V");
  if (fn != 0) {
    /* Convert UTF-8 bytes to UTF-16 chars via a Java string round-trip. */
    int64_t s = tool_str_new(p, n);
    jc_string *js = (jc_string *)(intptr_t)s;
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), js->length, 2);
    memcpy(a->data, js->chars, sizeof(uint16_t) * (size_t)js->length);
    ((void (*)(int64_t, int64_t, int64_t, int64_t))fn)(writer, (int64_t)(intptr_t)a, 0, js->length);
    return;
  }
  int64_t s = tool_str_new(p, n);
  jc_writer_write_str(writer, s);
}

/* ------------------------------------------------------------ enum values */

static int64_t enum_const(const char *clsName, const char *name, int32_t ord, int64_t *cache) {
  if (cache && *cache) return *cache;
  jc_class *k = jc_class_for_name(clsName);
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum *en = (jc_enum *)(intptr_t)o;
  en->name = (jc_string *)(intptr_t)tool_str_cstr(name);
  en->ordinal = ord;
  if (cache) *cache = o;
  return o;
}

static const char *stdloc_names[] = {
    "CLASS_OUTPUT", "SOURCE_OUTPUT", "CLASS_PATH", "SOURCE_PATH",
    "ANNOTATION_PROCESSOR_PATH", "ANNOTATION_PROCESSOR_MODULE_PATH",
    "PLATFORM_CLASS_PATH", "NATIVE_HEADER_OUTPUT", "MODULE_SOURCE_PATH",
    "UPGRADE_MODULE_PATH", "SYSTEM_MODULES", "MODULE_PATH", "PATCH_MODULE_PATH"};
#define STDLOC_COUNT 13
static int64_t g_stdlocs[STDLOC_COUNT];

int64_t jc_tool_stdloc_const(int32_t idx) {
  if (idx < 0 || idx >= STDLOC_COUNT) return 0;
  return enum_const("javax/tools/StandardLocation", stdloc_names[idx], idx, &g_stdlocs[idx]);
}

int64_t jc_tool_stdloc_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/tools/StandardLocation;"), STDLOC_COUNT, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < STDLOC_COUNT; i++) slots[i] = jc_tool_stdloc_const(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_tool_stdloc_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) {
    for (int i = 0; i < STDLOC_COUNT; i++) {
      if (strcmp(s, stdloc_names[i]) == 0) return jc_tool_stdloc_const(i);
    }
  }
  throw_exc("java/lang/IllegalArgumentException", "No enum constant javax.tools.StandardLocation");
  return 0;
}

int64_t jc_tool_stdloc_getName(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  if (ord < 0 || ord >= STDLOC_COUNT) return tool_str_cstr("");
  return tool_str_cstr(stdloc_names[ord]);
}

int32_t jc_tool_stdloc_isOutput(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  return ord == 0 || ord == 1 || ord == 7;
}

int32_t jc_tool_stdloc_isModule(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  return ord == 5 || ord == 8 || ord == 9 || ord == 10 || ord == 11 || ord == 12;
}

int64_t jc_tool_stdloc_locationFor(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) {
    for (int i = 0; i < STDLOC_COUNT; i++) {
      if (strcmp(s, stdloc_names[i]) == 0) return jc_tool_stdloc_const(i);
    }
  }
  return 0;
}

int64_t jc_tool_loc_getName(int64_t o) {
  if (o == 0) return tool_str_cstr("");
  jc_class *k = jc_class_of(o);
  void *fn = jc_reflect_method_fn(k, "getName", "()Ljava/lang/String;");
  if (fn) return call_i64_0(o, fn);
  if (class_extends(k, "javax/tools/StandardLocation")) return jc_tool_stdloc_getName(o);
  return tool_str_cstr("");
}

int32_t jc_tool_loc_isOutput(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  void *fn = jc_reflect_method_fn(k, "isOutputLocation", "()Z");
  if (fn) return call_i32_0(o, fn);
  if (class_extends(k, "javax/tools/StandardLocation")) return jc_tool_stdloc_isOutput(o);
  return 0;
}

static const char *jfo_kind_names[] = {"SOURCE", "CLASS", "HTML", "OTHER"};
static const char *jfo_kind_ext[] = {".java", ".class", ".html", ""};
static int64_t g_jfo_kinds[4];

int64_t jc_tool_jfo_kind_const(int32_t idx) {
  if (idx < 0 || idx >= 4) return 0;
  if (!g_jfo_kinds[idx]) {
    int64_t o = enum_const("javax/tools/JavaFileObject$Kind", jfo_kind_names[idx], idx, NULL);
    jc_class *k = jc_class_for_name("javax/tools/JavaFileObject$Kind");
    if (o && k) {
      jc_object *obj = (jc_object *)(intptr_t)o;
      obj->klass = k;
      *(int64_t *)((char *)(intptr_t)o + 24) = tool_str_cstr(jfo_kind_ext[idx]);
    }
    g_jfo_kinds[idx] = o;
  }
  return g_jfo_kinds[idx];
}

int64_t jc_tool_jfo_kind_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/tools/JavaFileObject$Kind;"), 4, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 4; i++) slots[i] = jc_tool_jfo_kind_const(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_tool_jfo_kind_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) {
    for (int i = 0; i < 4; i++) if (strcmp(s, jfo_kind_names[i]) == 0) return jc_tool_jfo_kind_const(i);
  }
  throw_exc("java/lang/IllegalArgumentException", "No enum constant JavaFileObject.Kind");
  return 0;
}

static const char *diag_kind_names[] = {"ERROR", "WARNING", "MANDATORY_WARNING", "NOTE", "OTHER"};
static int64_t g_diag_kinds[5];

int64_t jc_tool_diag_kind_const(int32_t idx) {
  if (idx < 0 || idx >= 5) return 0;
  return enum_const("javax/tools/Diagnostic$Kind", diag_kind_names[idx], idx, &g_diag_kinds[idx]);
}

int64_t jc_tool_diag_kind_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/tools/Diagnostic$Kind;"), 5, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 5; i++) slots[i] = jc_tool_diag_kind_const(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_tool_diag_kind_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) {
    for (int i = 0; i < 5; i++) if (strcmp(s, diag_kind_names[i]) == 0) return jc_tool_diag_kind_const(i);
  }
  throw_exc("java/lang/IllegalArgumentException", "No enum constant Diagnostic.Kind");
  return 0;
}

#define SRCVER_COUNT 22
static int64_t g_srcver[SRCVER_COUNT];

int64_t jc_sourceversion_const(int32_t ord) {
  if (ord < 0 || ord >= SRCVER_COUNT) return 0;
  if (!g_srcver[ord]) {
    char name[32];
    snprintf(name, sizeof name, "RELEASE_%d", ord);
    g_srcver[ord] = enum_const("javax/lang/model/SourceVersion", name, ord, NULL);
  }
  return g_srcver[ord];
}

int64_t jc_sourceversion_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/lang/model/SourceVersion;"), SRCVER_COUNT, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < SRCVER_COUNT; i++) slots[i] = jc_sourceversion_const(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_sourceversion_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s && strncmp(s, "RELEASE_", 8) == 0) {
    char *end = NULL;
    long n = strtol(s + 8, &end, 10);
    if (end && *end == 0 && n >= 0 && n < SRCVER_COUNT) return jc_sourceversion_const((int32_t)n);
  }
  throw_exc("java/lang/IllegalArgumentException", "No enum constant javax.lang.model.SourceVersion");
  return 0;
}

int64_t jc_sourceversion_latest(void) { return jc_sourceversion_const(21); }

static int is_java_ident_start(unsigned cp) {
  return cp == '_' || cp == '$' || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
         (cp >= 0x80 && cp < 0xD800);
}
static int is_java_ident_part(unsigned cp) {
  return is_java_ident_start(cp) || (cp >= '0' && cp <= '9');
}

/* Decode a simplified UTF-8 string enough for identifier/keyword checks. */
static int java_ident_cstr(const char *s, int allow_dots) {
  if (!s || !*s) return 0;
  const unsigned char *p = (const unsigned char *)s;
  int at_start = 1;
  while (*p) {
    unsigned cp = *p;
    int bytes = 1;
    if (cp >= 0xF0) { bytes = 4; cp &= 0x07; }
    else if (cp >= 0xE0) { bytes = 3; cp &= 0x0F; }
    else if (cp >= 0xC0) { bytes = 2; cp &= 0x1F; }
    for (int i = 1; i < bytes; i++) {
      if ((p[i] & 0xC0) != 0x80) return 0;
      cp = (cp << 6) | (p[i] & 0x3F);
    }
    if (allow_dots && cp == '.') {
      at_start = 1;
      p += bytes;
      continue;
    }
    if (at_start ? !is_java_ident_start(cp) : !is_java_ident_part(cp)) return 0;
    at_start = 0;
    p += bytes;
  }
  return !at_start;
}

int32_t jc_sourceversion_isIdentifier(int64_t cs) {
  char *s = tool_to_utf8(cs);
  return java_ident_cstr(s, 0);
}

int32_t jc_sourceversion_isName(int64_t cs) {
  char *s = tool_to_utf8(cs);
  return java_ident_cstr(s, 1);
}

int32_t jc_sourceversion_isName2(int64_t cs, int64_t ver) { (void)ver; return jc_sourceversion_isName(cs); }

static const char *keywords[] = {
    "abstract", "assert", "boolean", "break", "byte", "case", "catch", "char",
    "class", "const", "continue", "default", "do", "double", "else", "enum",
    "extends", "false", "final", "finally", "float", "for", "goto", "if",
    "implements", "import", "instanceof", "int", "interface", "long", "native",
    "new", "null", "package", "private", "protected", "public", "return",
    "short", "static", "strictfp", "super", "switch", "synchronized", "this",
    "throw", "throws", "transient", "true", "try", "void", "volatile", "while",
    "_", "record", "sealed", "permits", "var", "yield"};

int32_t jc_sourceversion_isKeyword(int64_t cs) {
  char *s = tool_to_utf8(cs);
  if (!s) return 0;
  size_t n = sizeof(keywords) / sizeof(keywords[0]);
  for (size_t i = 0; i < n; i++) if (strcmp(s, keywords[i]) == 0) return 1;
  return 0;
}

int32_t jc_sourceversion_isKeyword2(int64_t cs, int64_t ver) { (void)ver; return jc_sourceversion_isKeyword(cs); }

static const char *modifier_names[] = {
    "public", "protected", "private", "abstract", "static", "final",
    "transient", "volatile", "synchronized", "native", "strictfp",
    "default", "sealed", "non-sealed"};
#define MODIFIER_COUNT 14
static int64_t g_modifiers[MODIFIER_COUNT];

int64_t jc_tool_modifier_const(int32_t idx) {
  static const char *upper[] = {
      "PUBLIC", "PROTECTED", "PRIVATE", "ABSTRACT", "STATIC", "FINAL",
      "TRANSIENT", "VOLATILE", "SYNCHRONIZED", "NATIVE", "STRICTFP",
      "DEFAULT", "SEALED", "NON_SEALED"};
  if (idx < 0 || idx >= MODIFIER_COUNT) return 0;
  if (!g_modifiers[idx]) {
    g_modifiers[idx] = enum_const("javax/lang/model/element/Modifier", upper[idx], idx, NULL);
  }
  return g_modifiers[idx];
}

/* Modifier enum constants are uppercase in Java; override cached name. */
static int64_t modifier_const_upper(int32_t idx) {
  static const char *upper[] = {
      "PUBLIC", "PROTECTED", "PRIVATE", "ABSTRACT", "STATIC", "FINAL",
      "TRANSIENT", "VOLATILE", "SYNCHRONIZED", "NATIVE", "STRICTFP",
      "DEFAULT", "SEALED", "NON_SEALED"};
  if (idx < 0 || idx >= MODIFIER_COUNT) return 0;
  if (!g_modifiers[idx]) {
    g_modifiers[idx] = enum_const("javax/lang/model/element/Modifier", upper[idx], idx, NULL);
  }
  return g_modifiers[idx];
}

int64_t jc_tool_modifier_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/lang/model/element/Modifier;"), MODIFIER_COUNT, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < MODIFIER_COUNT; i++) slots[i] = modifier_const_upper(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_tool_modifier_valueOf(int64_t name) {
  static const char *upper[] = {
      "PUBLIC", "PROTECTED", "PRIVATE", "ABSTRACT", "STATIC", "FINAL",
      "TRANSIENT", "VOLATILE", "SYNCHRONIZED", "NATIVE", "STRICTFP",
      "DEFAULT", "SEALED", "NON_SEALED"};
  char *s = tool_to_utf8(name);
  if (s) {
    for (int i = 0; i < MODIFIER_COUNT; i++) if (strcmp(s, upper[i]) == 0) return modifier_const_upper(i);
  }
  throw_exc("java/lang/IllegalArgumentException", "No enum constant Modifier");
  return 0;
}

static const char *nesting_names[] = {"TOP_LEVEL", "MEMBER", "LOCAL", "ANONYMOUS"};
static int64_t g_nesting[4];

int64_t jc_tool_nesting_const(int32_t idx) {
  if (idx < 0 || idx >= 4) return 0;
  return enum_const("javax/lang/model/element/NestingKind", nesting_names[idx], idx, &g_nesting[idx]);
}

int64_t jc_tool_nesting_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/lang/model/element/NestingKind;"), 4, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 4; i++) slots[i] = jc_tool_nesting_const(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_tool_nesting_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) {
    for (int i = 0; i < 4; i++) if (strcmp(s, nesting_names[i]) == 0) return jc_tool_nesting_const(i);
  }
  throw_exc("java/lang/IllegalArgumentException", "No enum constant NestingKind");
  return 0;
}

/* The intrinsic emits jc_tool_modifier_const; expose uppercase modifier names. */
int64_t jc_tool_modifier_const_export(int32_t idx) { return modifier_const_upper(idx); }

int64_t jc_tool_modifier_toString(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  if (ord < 0 || ord >= MODIFIER_COUNT) return tool_str_cstr("");
  return tool_str_cstr(modifier_names[ord]);
}

/* ------------------------------ filesystem / process helpers */

static int mkdir_p(const char *path) {
  if (!path || !*path) return 0;
  char tmp[4096];
  size_t n = strlen(path);
  if (n >= sizeof tmp) return -1;
  memcpy(tmp, path, n + 1);
  for (size_t i = 1; i < n; i++) {
    if (tmp[i] == '/') {
      tmp[i] = 0;
      mkdir(tmp, 0777);
      tmp[i] = '/';
    }
  }
  mkdir(tmp, 0777);
  return 0;
}

static void rm_rf(const char *path) {
  if (!path || !*path) return;
  struct stat st;
  if (stat(path, &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    DIR *d = opendir(path);
    if (d) {
      struct dirent *e;
      while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        size_t n = strlen(path) + strlen(e->d_name) + 2;
        char *child = (char *)GC_MALLOC(n);
        snprintf(child, n, "%s/%s", path, e->d_name);
        rm_rf(child);
      }
      closedir(d);
    }
#ifndef _WIN32
    rmdir(path);
#else
    _rmdir(path);
#endif
  } else {
    remove(path);
  }
}

static void temp_dir_create(char *out, size_t cap) {
#ifdef _WIN32
  char base[1024];
  DWORD n = GetTempPathA(sizeof base, base);
  if (n == 0 || n >= sizeof base) snprintf(base, sizeof base, ".\\");
  snprintf(out, cap, "%sjc-compiler-XXXXXX", base);
  char *res = _mktemp(out);
  if (res == NULL) snprintf(out, cap, "jc-compiler-tmp");
  mkdir_p(out);
#else
  const char *base = getenv("TMPDIR");
  if (!base || !*base) base = "/tmp";
  snprintf(out, cap, "%s/jc-compiler-XXXXXX", base);
  if (mkdtemp(out) == NULL) snprintf(out, cap, "/tmp/jc-compiler-tmp");
#endif
}

static char *read_file_all(const char *path, size_t *out_len) {
  if (out_len) *out_len = 0;
  if (!path) return NULL;
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz < 0) { fclose(f); return NULL; }
  fseek(f, 0, SEEK_SET);
  char *buf = (char *)GC_MALLOC((size_t)sz + 1);
  size_t n = fread(buf, 1, (size_t)sz, f);
  fclose(f);
  buf[n] = '\0';
  if (out_len) *out_len = n;
  return buf;
}

static int write_file_all(const char *path, const char *data, size_t len) {
  size_t plen = strlen(path);
  char *dir = (char *)GC_MALLOC(plen + 1);
  memcpy(dir, path, plen + 1);
  for (size_t i = plen; i > 0; i--) {
    if (dir[i] == '/') {
      dir[i] = 0;
      mkdir_p(dir);
      break;
    }
  }
  FILE *f = jc_sys_fopen(path, "wb");
  if (!f) return -1;
  if (len > 0) fwrite(data, 1, len, f);
  fclose(f);
  return 0;
}

static int file_exists(const char *path) {
  struct stat st;
  return path && stat(path, &st) == 0;
}

static int file_executable(const char *path) {
  if (!path || !*path) return 0;
#ifdef _WIN32
  return file_exists(path) != 0;
#else
  return access(path, X_OK) == 0;
#endif
}

static const char *find_javac(void) {
  const char *jh = getenv("JAVA_HOME");
  static char cand[4096];
  if (jh && *jh) {
#ifdef _WIN32
    snprintf(cand, sizeof cand, "%s\\bin\\javac.exe", jh);
#else
    snprintf(cand, sizeof cand, "%s/bin/javac", jh);
#endif
    if (file_exists(cand)) return cand;
  }
  return "javac";
}

int jc_host_javac_available(void) {
  const char *jh = getenv("JAVA_HOME");
  char cand[4096];
  if (jh && *jh) {
#ifdef _WIN32
    snprintf(cand, sizeof cand, "%s\\bin\\javac.exe", jh);
#else
    snprintf(cand, sizeof cand, "%s/bin/javac", jh);
#endif
    if (file_executable(cand)) return 1;
  }
  const char *path = getenv("PATH");
  if (!path || !*path) return 0;
  const char *p = path;
  while (*p) {
#ifdef _WIN32
    const char *sep = strchr(p, ';');
#else
    const char *sep = strchr(p, ':');
#endif
    size_t n = sep ? (size_t)(sep - p) : strlen(p);
    if (n > 0 && n + 16 < sizeof cand) {
      memcpy(cand, p, n);
      cand[n] = 0;
#ifdef _WIN32
      snprintf(cand + n, sizeof cand - n, "\\javac.exe");
#else
      snprintf(cand + n, sizeof cand - n, "/javac");
#endif
      if (file_executable(cand)) return 1;
    }
    if (!sep) break;
    p = sep + 1;
  }
  return 0;
}

static int run_command_capture(char **argv, char **outbuf, size_t *outlen,
                               char **errbuf, size_t *errlen, int *exitcode) {
  *outbuf = NULL; *outlen = 0; *errbuf = NULL; *errlen = 0; *exitcode = 127;
#if defined(JC_RESTRICT_PROCESS)
  (void)argv;
  *outbuf = tool_dup_c("");
  *errbuf = tool_dup_c("process creation is not supported on iOS");
  *outlen = 0;
  *errlen = strlen(*errbuf);
  return 0;
#else
  char tmp[1024];
  temp_dir_create(tmp, sizeof tmp);
  size_t tlen = strlen(tmp) + 32;
  char *outpath = (char *)GC_MALLOC(tlen);
  char *errpath = (char *)GC_MALLOC(tlen);
  snprintf(outpath, tlen, "%s/stdout", tmp);
  snprintf(errpath, tlen, "%s/stderr", tmp);
  int code = 127;
#ifndef _WIN32
  pid_t pid = fork();
  if (pid == 0) {
    int fdout = open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int fderr = open(errpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int fdnull = open("/dev/null", O_RDONLY);
    if (fdnull >= 0) { dup2(fdnull, 0); close(fdnull); }
    if (fdout >= 0) { dup2(fdout, 1); close(fdout); }
    if (fderr >= 0) { dup2(fderr, 2); close(fderr); }
    execvp(argv[0], argv);
    _exit(127);
  } else if (pid > 0) {
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st)) code = WEXITSTATUS(st);
    else if (WIFSIGNALED(st)) code = 128 + WTERMSIG(st);
  }
#else
  int fdout = _open(outpath, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY,
                   _S_IREAD | _S_IWRITE);
  int fderr = _open(errpath, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY,
                   _S_IREAD | _S_IWRITE);
  int saved_out = _dup(1);
  int saved_err = _dup(2);
  if (fdout >= 0) { _dup2(fdout, 1); _close(fdout); }
  if (fderr >= 0) { _dup2(fderr, 2); _close(fderr); }
  intptr_t rc = _spawnvp(_P_WAIT, argv[0], (const char *const *)argv);
  if (saved_out >= 0) { _dup2(saved_out, 1); _close(saved_out); }
  if (saved_err >= 0) { _dup2(saved_err, 2); _close(saved_err); }
  code = rc < 0 ? 127 : (int)rc;
#endif
  *outbuf = read_file_all(outpath, outlen);
  *errbuf = read_file_all(errpath, errlen);
  if (!*outbuf) { *outbuf = tool_dup_c(""); *outlen = 0; }
  if (!*errbuf) { *errbuf = tool_dup_c(""); *errlen = 0; }
  remove(outpath);
  remove(errpath);
  rm_rf(tmp);
  *exitcode = code;
  return 0;
#endif
}

/* -------------------------------------------------------- file objects */

static int64_t make_uri(const char *spec) {
  jc_class *k = jc_class_for_name("java/net/URI");
  if (!k) return 0;
  int64_t u = (int64_t)(intptr_t)jc_alloc(k);
  jc_uri_init(u, tool_str_cstr(spec));
  return u;
}

static char *abs_path_c(const char *path) {
  if (!path) return tool_dup_c("");
#ifndef _WIN32
  if (path[0] == '/') return tool_dup_c(path);
  char cwd[4096];
  if (!getcwd(cwd, sizeof cwd)) return tool_dup_c(path);
#else
  if (strlen(path) > 2 && path[1] == ':') return tool_dup_c(path);
  char cwd[4096];
  if (!_getcwd(cwd, sizeof cwd)) return tool_dup_c(path);
#endif
  size_t n = strlen(cwd) + strlen(path) + 2;
  char *out = (char *)GC_MALLOC(n);
  snprintf(out, n, "%s/%s", cwd, path);
  return out;
}

static int kind_for_path(const char *path) {
  size_t n = path ? strlen(path) : 0;
  if (n >= 5 && strcmp(path + n - 5, ".java") == 0) return 0;
  if (n >= 6 && strcmp(path + n - 6, ".class") == 0) return 1;
  if (n >= 5 && (strcmp(path + n - 5, ".html") == 0 || strcmp(path + n - 5, ".HTML") == 0)) return 2;
  return 3;
}

static int64_t make_file_object(const char *path, int32_t kind) {
  char *abs = abs_path_c(path);
  char uri_raw[4096];
  /* Percent-encode spaces; enough for typical source paths. */
  char enc[8192];
  size_t e = 0;
  for (size_t i = 0; abs[i] && e + 4 < sizeof enc; i++) {
    unsigned char c = (unsigned char)abs[i];
    if (c == ' ') { enc[e++] = '%'; enc[e++] = '2'; enc[e++] = '0'; }
    else enc[e++] = (char)c;
  }
  enc[e] = 0;
  if (enc[0] == '/') snprintf(uri_raw, sizeof uri_raw, "file://%s", enc);
  else snprintf(uri_raw, sizeof uri_raw, "file:/%s", enc);
  int64_t uri = make_uri(uri_raw);
  int64_t fo = new_obj("com/sun/tools/javac/file/RegularFileObject");
  if (!fo) fo = new_obj("javax/tools/SimpleJavaFileObject");
  *(int64_t *)((char *)(intptr_t)fo + 8) = uri;
  *(int64_t *)((char *)(intptr_t)fo + 16) = jc_tool_jfo_kind_const(kind);
  return fo;
}

static char *uri_path_of(int64_t uri) {
  if (!uri) return NULL;
  int64_t p = jc_uri_getPath(uri);
  return tool_to_utf8(p);
}

static char *fileobj_path(int64_t fo) {
  if (!fo) return NULL;
  jc_class *k = jc_class_of(fo);
  if (k && (strcmp(k->name, "javax/tools/SimpleJavaFileObject") == 0 ||
            class_extends(k, "javax/tools/SimpleJavaFileObject"))) {
    int64_t uri = *(int64_t *)((char *)(intptr_t)fo + 8);
    char *p = uri_path_of(uri);
    if (p && *p) return p;
  }
  return NULL;
}

static JC_THREAD_LOCAL int64_t g_super_obj = 0;

static int has_compiled(int64_t o, const char *name, const char *desc, void **out) {
  if (!o || o == g_super_obj) return 0;
  void *fn = jc_reflect_method_fn(jc_class_of(o), name, desc);
  if (fn) { if (out) *out = fn; return 1; }
  return 0;
}

static int64_t fo_forward_delegate(int64_t o) {
  jc_class *k = jc_class_of(o);
  if (k && class_extends(k, "javax/tools/ForwardingFileObject")) {
    return *(int64_t *)((char *)(intptr_t)o + 8);
  }
  return 0;
}

int64_t jc_tool_sjfo_init(int64_t o, int64_t uri, int64_t kind) {
  *(int64_t *)((char *)(intptr_t)o + 8) = uri;
  *(int64_t *)((char *)(intptr_t)o + 16) = kind;
  return 0;
}

void jc_tool_ffo_init(int64_t o, int64_t delegate) {
  *(int64_t *)((char *)(intptr_t)o + 8) = delegate;
}

int64_t jc_tool_fo_toUri(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "toUri", "()Ljava/net/URI;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_toUri(d);
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int64_t jc_tool_fo_getName(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "getName", "()Ljava/lang/String;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_getName(d);
  char *p = uri_path_of(jc_tool_fo_toUri(o));
  return tool_str_cstr(p ? p : "");
}

static char *fileobj_content(int64_t o, int *is_file_backed) {
  if (is_file_backed) *is_file_backed = 0;
  if (!o) return NULL;
  void *fn = NULL;
  if (has_compiled(o, "getCharContent", "(Z)Ljava/lang/CharSequence;", &fn)) {
    int64_t s = call_i64_1(o, fn, 1);
    if (!s) return tool_dup_c("");
    char *u = tool_to_utf8(s);
    return u ? u : tool_dup_c("");
  }
  int64_t d = fo_forward_delegate(o);
  if (d) return fileobj_content(d, is_file_backed);
  char *path = fileobj_path(o);
  if (path && file_exists(path)) {
    if (is_file_backed) *is_file_backed = 1;
    size_t n = 0;
    char *data = read_file_all(path, &n);
    if (!data) return tool_dup_c("");
    if (n == 0) return tool_dup_c("");
    return data;
  }
  /* If this is a SimpleJavaFileObject with toUri not file scheme, there is no
     textual content unless a subclass overrode getCharContent. */
  throw_exc("java/lang/UnsupportedOperationException", "not a file");
  return NULL;
}

int64_t jc_tool_fo_getCharContent(int64_t o, int64_t ignore) {
  (void)ignore;
  int file_backed = 0;
  char *data = fileobj_content(o, &file_backed);
  if (!data) return tool_str_cstr("");
  return tool_str_cstr(data);
}

int64_t jc_tool_fo_openInputStream(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "openInputStream", "()Ljava/io/InputStream;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_openInputStream(d);
  char *path = fileobj_path(o);
  char *data = NULL;
  size_t n = 0;
  if (path && file_exists(path)) {
    data = read_file_all(path, &n);
  } else {
    int file_backed = 0;
    data = fileobj_content(o, &file_backed);
    n = data ? strlen(data) : 0;
  }
  if (!data) data = tool_dup_c("");
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)n, 1);
  if (n > 0) memcpy(a->data, data, n);
  int64_t in = new_obj("java/io/ByteArrayInputStream");
  jc_bais_init(in, (int64_t)(intptr_t)a, 0, -1);
  return in;
}

int64_t jc_tool_fo_openOutputStream(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "openOutputStream", "()Ljava/io/OutputStream;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_openOutputStream(d);
  char *path = fileobj_path(o);
  jc_class *k = o ? jc_class_of(o) : NULL;
  if (!path || !k || !class_extends(k, "com/sun/tools/javac/file/RegularFileObject")) {
    throw_exc("java/lang/UnsupportedOperationException", "openOutputStream");
    return 0;
  }
  size_t plen = strlen(path);
  char *dir = (char *)GC_MALLOC(plen + 1);
  memcpy(dir, path, plen + 1);
  for (size_t i = plen; i > 0; i--) {
    if (dir[i] == '/') { dir[i] = 0; mkdir_p(dir); break; }
  }
  int64_t f = new_obj("java/io/File");
  jc_file_init_str(f, tool_str_cstr(path));
  int64_t os = new_obj("java/io/FileOutputStream");
  jc_os_init_file_obj(os, f, 0);
  return os;
}

int64_t jc_tool_fo_openReader(int64_t o, int64_t ignore) {
  (void)ignore;
  void *fn = NULL;
  if (has_compiled(o, "openReader", "(Z)Ljava/io/Reader;", &fn)) return call_i64_1(o, fn, 1);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_openReader(d, ignore);
  char *path = fileobj_path(o);
  if (path && file_exists(path)) {
    int64_t f = new_obj("java/io/File");
    jc_file_init_str(f, tool_str_cstr(path));
    int64_t r = new_obj("java/io/FileReader");
    jc_reader_open_file_obj(r, f);
    return r;
  }
  int64_t content = jc_tool_fo_getCharContent(o, 1);
  int64_t r = new_obj("java/io/StringReader");
  jc_reader_init(r, content);
  return r;
}

int64_t jc_tool_fo_openWriter(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "openWriter", "()Ljava/io/Writer;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_openWriter(d);
  char *path = fileobj_path(o);
  if (!path) {
    throw_exc("java/lang/UnsupportedOperationException", "no file path");
    return 0;
  }
  int64_t f = new_obj("java/io/File");
  jc_file_init_str(f, tool_str_cstr(path));
  int64_t w = new_obj("java/io/FileWriter");
  jc_writer_file_init_obj(w, f, 0);
  return w;
}

int64_t jc_tool_fo_getLastModified(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "getLastModified", "()J", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_getLastModified(d);
  char *path = fileobj_path(o);
  struct stat st;
  if (path && stat(path, &st) == 0) return (int64_t)st.st_mtime * 1000LL;
  return 0;
}

int32_t jc_tool_fo_delete(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "delete", "()Z", &fn)) return call_i32_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_delete(d);
  char *path = fileobj_path(o);
  return path && remove(path) == 0;
}

int64_t jc_tool_fo_toString(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "toString", "()Ljava/lang/String;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_fo_toString(d);
  int64_t uri = jc_tool_fo_toUri(o);
  char *u = uri ? tool_to_utf8(jc_uri_toString(uri)) : tool_dup_c("");
  char buf[4096];
  const char *nm = "SimpleJavaFileObject";
  snprintf(buf, sizeof buf, "%s[%s]", nm, u ? u : "");
  return tool_str_cstr(buf);
}

int64_t jc_tool_jfo_getKind(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "getKind", "()Ljavax/tools/JavaFileObject$Kind;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_jfo_getKind(d);
  return *(int64_t *)((char *)(intptr_t)o + 16);
}

int32_t jc_tool_jfo_isNameCompatible(int64_t o, int64_t simple, int64_t kind) {
  void *fn = NULL;
  if (has_compiled(o, "isNameCompatible", "(Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Z", &fn)) {
    return call_i32_1(o, fn, simple) != 0;
  }
  /* two-arg override uses has_compiled below */
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_jfo_isNameCompatible(d, simple, kind);
  int64_t own = jc_tool_jfo_getKind(o);
  if (own != kind) return 0;
  char *s = tool_to_utf8(simple);
  char *p = uri_path_of(jc_tool_fo_toUri(o));
  if (!s || !p) return 0;
  int32_t k = jc_enum_ordinal(kind);
  const char *ext = (k >= 0 && k < 4) ? jfo_kind_ext[k] : "";
  size_t sl = strlen(s), el = strlen(ext), pl = strlen(p);
  if (pl < sl + el) return 0;
  if (strcmp(p + pl - sl - el, s) != 0) { /* fall through */ }
  char suffix[4096];
  snprintf(suffix, sizeof suffix, "%s%s", s, ext);
  size_t sufl = strlen(suffix);
  if (pl < sufl || strcmp(p + pl - sufl, suffix) != 0) return 0;
  if (pl == sufl) return 1;
  char before = p[pl - sufl - 1];
  return before == '/' || before == '\\';
}

int64_t jc_tool_jfo_getNestingKind(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "getNestingKind", "()Ljavax/lang/model/element/NestingKind;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_jfo_getNestingKind(d);
  return 0;
}

int64_t jc_tool_jfo_getAccessLevel(int64_t o) {
  void *fn = NULL;
  if (has_compiled(o, "getAccessLevel", "()Ljavax/lang/model/element/Modifier;", &fn)) return call_i64_0(o, fn);
  int64_t d = fo_forward_delegate(o);
  if (d) return jc_tool_jfo_getAccessLevel(d);
  return 0;
}

/* ---------------------------- file manager standard implementation */

typedef struct fm_state {
  int64_t listener;
  int64_t locale;
  int64_t charset;
  int64_t files[STDLOC_COUNT]; /* ArrayList of java.io.File */
} fm_state;

static fm_state *fm_of(int64_t o) {
  if (!o) return NULL;
  return *(fm_state **)((char *)(intptr_t)o + 8);
}

static int loc_index(int64_t loc) {
  if (!loc) return -1;
  jc_class *k = jc_class_of(loc);
  if (k && class_extends(k, "javax/tools/StandardLocation")) return jc_enum_ordinal(loc);
  char *name = tool_to_utf8(jc_tool_loc_getName(loc));
  if (!name) return -1;
  for (int i = 0; i < STDLOC_COUNT; i++) if (strcmp(name, stdloc_names[i]) == 0) return i;
  return -1;
}

static int64_t new_file(const char *path) {
  int64_t f = new_obj("java/io/File");
  jc_file_init_str(f, tool_str_cstr(path));
  return f;
}

static int fm_is_forwarding(int64_t fm, int64_t *delegate) {
  if (!fm) return 0;
  jc_class *k = jc_class_of(fm);
  if (k && class_extends(k, "javax/tools/ForwardingJavaFileManager")) {
    if (delegate) *delegate = *(int64_t *)((char *)(intptr_t)fm + 8);
    return 1;
  }
  return 0;
}

static void fm_location_paths(int64_t fm, int idx, strlist *out) {
  if (idx < 0 || idx >= STDLOC_COUNT || !fm) return;
  int64_t delegate = 0;
  if (fm_is_forwarding(fm, &delegate)) {
    if (!has_compiled(fm, "getLocation", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;", NULL)) {
      fm_location_paths(delegate, idx, out);
      return;
    }
  }
  jc_class *k = jc_class_of(fm);
  if (k && (strcmp(k->name, "com/sun/tools/javac/file/JavacFileManager") == 0 ||
            class_extends(k, "com/sun/tools/javac/file/JavacFileManager"))) {
    fm_state *st = fm_of(fm);
    if (!st) return;
    int64_t list = st->files[idx];
    if (!list) return;
    jc_list *l = (jc_list *)(intptr_t)list;
    for (int32_t i = 0; i < l->size; i++) {
      int64_t f = l->elems[i];
      char *p = tool_to_utf8(jc_file_getPath(f));
      if (p) sl_push(out, p);
    }
    return;
  }
  /* Custom implementation: try its getLocation. */
  int64_t loc = jc_tool_stdloc_const(idx);
  objlist objs = {0};
  void *fn = NULL;
  if (has_compiled(fm, "getLocation", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;", &fn)) {
    int64_t itobj = call_i64_1(fm, fn, loc);
    read_iterable_objs(itobj, &objs);
    for (int i = 0; i < objs.n; i++) {
      int64_t v = objs.v[i];
      char *p = NULL;
      if (jc_class_of(v) && strcmp(jc_class_of(v)->name, "java/io/File") == 0)
        p = tool_to_utf8(jc_file_getPath(v));
      else
        p = tool_to_utf8(jc_path_toString(v));
      if (p) sl_push(out, p);
    }
  }
}

static int fm_has_compiled_output(int64_t fm) {
  if (!fm) return 0;
  if (has_compiled(fm, "getJavaFileForOutput",
                   "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;", NULL))
    return 1;
  if (has_compiled(fm, "getFileForOutput",
                   "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;", NULL))
    return 1;
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) return fm_has_compiled_output(d);
  jc_class *k = jc_class_of(fm);
  if (k && (strcmp(k->name, "com/sun/tools/javac/file/JavacFileManager") == 0 ||
            class_extends(k, "com/sun/tools/javac/file/JavacFileManager"))) return 0;
  if (k && strcmp(k->name, "javax/tools/ForwardingJavaFileManager") == 0) return 0;
  return 0;
}

int64_t jc_tool_compiler_getStandardFileManager(int64_t self, int64_t listener, int64_t locale, int64_t charset) {
  (void)self;
  int64_t fm = new_obj("com/sun/tools/javac/file/JavacFileManager");
  fm_state *st = (fm_state *)GC_MALLOC(sizeof(fm_state));
  st->listener = listener;
  st->locale = locale;
  st->charset = charset;
  *(fm_state **)((char *)(intptr_t)fm + 8) = st;
  return fm;
}

void jc_tool_ffm_init(int64_t o, int64_t delegate) {
  *(int64_t *)((char *)(intptr_t)o + 8) = delegate;
}

static void fm_set_location_list(int64_t fm, int idx, int64_t list) {
  if (!fm || idx < 0 || idx >= STDLOC_COUNT) return;
  int64_t delegate = 0;
  if (fm_is_forwarding(fm, &delegate) &&
      !has_compiled(fm, "setLocation", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/Iterable;)V", NULL)) {
    fm_set_location_list(delegate, idx, list);
    return;
  }
  fm_state *st = fm_of(fm);
  if (!st) return;
  st->files[idx] = list;
}

void jc_tool_sfm_setLocation(int64_t fm, int64_t loc, int64_t iterable) {
  int idx = loc_index(loc);
  if (idx < 0) return;
  if (iterable == 0) {
    fm_set_location_list(fm, idx, 0);
    return;
  }
  objlist objs = {0};
  read_iterable_objs(iterable, &objs);
  int64_t list = new_obj("java/util/ArrayList");
  jc_list_init(list);
  for (int i = 0; i < objs.n; i++) jc_list_add(list, objs.v[i]);
  fm_set_location_list(fm, idx, list);
}

void jc_tool_sfm_setLocationFromPaths(int64_t fm, int64_t loc, int64_t coll) {
  int idx = loc_index(loc);
  if (idx < 0) return;
  objlist objs = {0};
  read_iterable_objs(coll, &objs);
  int64_t list = new_obj("java/util/ArrayList");
  jc_list_init(list);
  for (int i = 0; i < objs.n; i++) {
    char *p = tool_to_utf8(jc_path_toString(objs.v[i]));
    if (p) jc_list_add(list, new_file(p));
  }
  fm_set_location_list(fm, idx, list);
}

int64_t jc_tool_sfm_getLocation(int64_t fm, int64_t loc) {
  if (!fm || !loc) return 0;
  int idx = loc_index(loc);
  if (idx < 0) return 0;
  int64_t delegate = 0;
  if (fm_is_forwarding(fm, &delegate) &&
      !has_compiled(fm, "getLocation", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;", NULL)) {
    return jc_tool_sfm_getLocation(delegate, loc);
  }
  fm_state *st = fm_of(fm);
  if (st && st->files[idx]) return st->files[idx];
  void *fn = NULL;
  if (has_compiled(fm, "getLocation",
                   "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;", &fn))
    return call_i64_1(fm, fn, loc);
  return 0;
}

int64_t jc_tool_sfm_getLocationAsPaths(int64_t fm, int64_t loc) {
  int64_t files = jc_tool_sfm_getLocation(fm, loc);
  if (!files) return 0;
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  objlist objs = {0};
  read_iterable_objs(files, &objs);
  for (int i = 0; i < objs.n; i++) {
    char *p = tool_to_utf8(jc_file_getPath(objs.v[i]));
    if (p) jc_list_add(out, jc_path_of_string(tool_str_cstr(p)));
  }
  return out;
}

static int64_t make_file_object_for_path_str(int64_t str) {
  char *p = tool_to_utf8(str);
  if (!p) return 0;
  return make_file_object(p, kind_for_path(p));
}

int64_t jc_tool_sfm_getJavaFileObjectsFromFiles(int64_t fm, int64_t iterable) {
  (void)fm;
  objlist objs = {0};
  read_iterable_objs(iterable, &objs);
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  for (int i = 0; i < objs.n; i++) {
    char *p = tool_to_utf8(jc_file_getPath(objs.v[i]));
    if (p) jc_list_add(out, make_file_object(p, kind_for_path(p)));
  }
  return out;
}

int64_t jc_tool_sfm_getJavaFileObjects_files(int64_t fm, int64_t arr) {
  (void)fm;
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  if (arr) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) {
      char *p = tool_to_utf8(jc_file_getPath(slots[i]));
      if (p) jc_list_add(out, make_file_object(p, kind_for_path(p)));
    }
  }
  return out;
}

int64_t jc_tool_sfm_getJavaFileObjectsFromStrings(int64_t fm, int64_t iterable) {
  (void)fm;
  strlist ss = {0};
  read_iterable_strings(iterable, &ss);
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  for (int i = 0; i < ss.n; i++) {
    if (ss.v[i]) jc_list_add(out, make_file_object(ss.v[i], kind_for_path(ss.v[i])));
  }
  return out;
}

int64_t jc_tool_sfm_getJavaFileObjects_strings(int64_t fm, int64_t arr) {
  (void)fm;
  strlist ss = {0};
  read_string_array(arr, &ss);
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  for (int i = 0; i < ss.n; i++) {
    if (ss.v[i]) jc_list_add(out, make_file_object(ss.v[i], kind_for_path(ss.v[i])));
  }
  return out;
}

int64_t jc_tool_sfm_getJavaFileObjectsFromPaths(int64_t fm, int64_t iterable) {
  (void)fm;
  objlist objs = {0};
  read_iterable_objs(iterable, &objs);
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  for (int i = 0; i < objs.n; i++) {
    char *p = tool_to_utf8(jc_path_toString(objs.v[i]));
    if (p) jc_list_add(out, make_file_object(p, kind_for_path(p)));
  }
  return out;
}

int64_t jc_tool_sfm_getJavaFileObjects_pathArr(int64_t fm, int64_t arr) {
  (void)fm;
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  if (arr) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) {
      char *p = tool_to_utf8(jc_path_toString(slots[i]));
      if (p) jc_list_add(out, make_file_object(p, kind_for_path(p)));
    }
  }
  return out;
}

int64_t jc_tool_fm_getClassLoader(int64_t fm, int64_t loc) {
  (void)fm; (void)loc;
  return jc_classloader_getSystem();
}

static int fm_kind_selected(int64_t kinds, int kind) {
  if (!kinds) return 1;
  if (jc_set_size(kinds) == 0) return 0;
  return jc_set_contains(kinds, jc_tool_jfo_kind_const(kind)) != 0;
}

static void fm_list_walk(const char *dir, int recurse, int64_t kinds, int64_t out, int depth) {
  if (!dir || depth > 32) return;
  DIR *dp = opendir(dir);
  if (!dp) return;
  struct dirent *e;
  while ((e = readdir(dp)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    size_t n = strlen(dir) + strlen(e->d_name) + 2;
    char *p = (char *)GC_MALLOC(n);
    snprintf(p, n, "%s/%s", dir, e->d_name);
    struct stat st;
    if (stat(p, &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) {
      if (recurse) fm_list_walk(p, recurse, kinds, out, depth + 1);
      continue;
    }
    int kind = kind_for_path(p);
    if (!fm_kind_selected(kinds, kind)) continue;
    jc_list_add(out, make_file_object(p, kind));
  }
  closedir(dp);
}

int64_t jc_tool_fm_list(int64_t fm, int64_t loc, int64_t pkg, int64_t kinds, int64_t recurse) {
  void *fn = NULL;
  if (has_compiled(fm, "list", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/util/Set;Z)Ljava/lang/Iterable;", &fn))
    return call_i64_4(fm, fn, loc, pkg, kinds, recurse);
  int idx = loc_index(loc);
  strlist dirs = {0};
  fm_location_paths(fm, idx, &dirs);
  char *pkgc = tool_to_utf8(pkg);
  int64_t out = new_obj("java/util/ArrayList");
  jc_list_init(out);
  for (int d = 0; d < dirs.n; d++) {
    char dir[4096];
    if (pkgc && *pkgc) {
      char pkgpath[2048];
      size_t k = 0;
      for (const char *q = pkgc; *q && k + 2 < sizeof pkgpath; q++)
        pkgpath[k++] = (*q == '.') ? '/' : *q;
      pkgpath[k] = 0;
      snprintf(dir, sizeof dir, "%s/%s", dirs.v[d], pkgpath);
    } else {
      snprintf(dir, sizeof dir, "%s", dirs.v[d]);
    }
    fm_list_walk(dir, recurse != 0, kinds, out, 0);
  }
  return out;
}

int64_t jc_tool_fm_inferBinaryName(int64_t fm, int64_t loc, int64_t fo) {
  void *fn = NULL;
  if (has_compiled(fm, "inferBinaryName",
                   "(Ljavax/tools/JavaFileManager$Location;Ljavax/tools/JavaFileObject;)Ljava/lang/String;", &fn))
    return call_i64_2(fm, fn, loc, fo);
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) return jc_tool_fm_inferBinaryName(d, loc, fo);
  char *p = NULL;
  if (fo) p = uri_path_of(jc_tool_fo_toUri(fo));
  if (!p) return tool_str_cstr("");
  const char *rel = p;
  int idx = loc_index(loc);
  strlist dirs = {0};
  fm_location_paths(fm, idx, &dirs);
  size_t best = 0;
  for (int i = 0; i < dirs.n; i++) {
    const char *dir = dirs.v[i];
    size_t dl = strlen(dir);
    while (dl > 1 && dir[dl - 1] == '/') dl--;
    if (dl > 0 && strncmp(p, dir, dl) == 0 && p[dl] == '/' && dl + 1 > best) {
      best = dl + 1;
      rel = p + dl + 1;
    }
  }
  size_t n = strlen(rel);
  int32_t kd = fo ? jc_enum_ordinal(jc_tool_jfo_getKind(fo)) : 1;
  if (kd < 0 || kd >= 4) kd = 1;
  const char *ext = jfo_kind_ext[kd];
  size_t el = strlen(ext);
  if (el > 0 && n > el && strcmp(rel + n - el, ext) == 0) n -= el;
  char *out = (char *)GC_MALLOC(n + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) out[k++] = (rel[i] == '/') ? '.' : rel[i];
  out[k] = 0;
  return tool_str_cstr(out);
}

int32_t jc_tool_fm_isSameFile(int64_t fm, int64_t a, int64_t b) {
  (void)fm;
  if (!a || !b) return 0;
  char *pa = uri_path_of(jc_tool_fo_toUri(a));
  char *pb = uri_path_of(jc_tool_fo_toUri(b));
  return pa && pb && strcmp(pa, pb) == 0;
}

int32_t jc_tool_fm_handleOption(int64_t fm, int64_t option, int64_t args) {
  (void)fm; (void)option; (void)args;
  return 0;
}

int32_t jc_tool_fm_hasLocation(int64_t fm, int64_t loc) {
  if (!fm || !loc) return 0;
  int idx = loc_index(loc);
  if (idx < 0) return 0;
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d) &&
      !has_compiled(fm, "hasLocation", "(Ljavax/tools/JavaFileManager$Location;)Z", NULL))
    return jc_tool_fm_hasLocation(d, loc);
  fm_state *st = fm_of(fm);
  if (st && st->files[idx]) return 1;
  void *fn = NULL;
  if (has_compiled(fm, "hasLocation",
                   "(Ljavax/tools/JavaFileManager$Location;)Z", &fn))
    return call_i32_1(fm, fn, loc) != 0;
  return 0;
}

static char *location_first_dir(int64_t fm, int idx) {
  strlist ds = {0};
  fm_location_paths(fm, idx, &ds);
  if (ds.n > 0) return ds.v[0];
  return tool_dup_c(".");
}

int64_t jc_tool_fm_getJavaFileForInput(int64_t fm, int64_t loc, int64_t clsName, int64_t kind) {
  void *fn = NULL;
  if (has_compiled(fm, "getJavaFileForInput",
                   "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Ljavax/tools/JavaFileObject;", &fn))
    return call_i64_3(fm, fn, loc, clsName, kind);
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) return jc_tool_fm_getJavaFileForInput(d, loc, clsName, kind);
  int idx = loc_index(loc);
  char *dir = location_first_dir(fm, idx);
  char *name = tool_to_utf8(clsName);
  if (!name) return 0;
  char rel[4096];
  size_t k = 0;
  for (size_t i = 0; name[i] && k + 2 < sizeof rel; i++) rel[k++] = name[i] == '.' ? '/' : name[i];
  rel[k] = 0;
  int32_t kd = kind ? jc_enum_ordinal(kind) : 0;
  const char *ext = (kd >= 0 && kd < 4) ? jfo_kind_ext[kd] : "";
  size_t n = strlen(dir) + strlen(rel) + strlen(ext) + 2;
  char *path = (char *)GC_MALLOC(n);
  snprintf(path, n, "%s/%s%s", dir, rel, ext);
  if (!file_exists(path)) return 0;
  return make_file_object(path, kd >= 0 && kd < 4 ? kd : 0);
}

int64_t jc_tool_fm_getJavaFileForOutput(int64_t fm, int64_t loc, int64_t clsName, int64_t kind, int64_t sibling) {
  (void)sibling;
  void *fn = NULL;
  if (has_compiled(fm, "getJavaFileForOutput",
                   "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;", &fn))
    return call_i64_4(fm, fn, loc, clsName, kind, sibling);
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) return jc_tool_fm_getJavaFileForOutput(d, loc, clsName, kind, sibling);
  int idx = loc_index(loc);
  char *dir = location_first_dir(fm, idx);
  char *name = tool_to_utf8(clsName);
  if (!name) return 0;
  char rel[4096];
  size_t k = 0;
  for (size_t i = 0; name[i] && k + 2 < sizeof rel; i++) rel[k++] = name[i] == '.' ? '/' : name[i];
  rel[k] = 0;
  int32_t kd = kind ? jc_enum_ordinal(kind) : 1;
  if (kd < 0 || kd >= 4) kd = 1;
  const char *ext = jfo_kind_ext[kd];
  size_t n = strlen(dir) + strlen(rel) + strlen(ext) + 2;
  char *path = (char *)GC_MALLOC(n);
  snprintf(path, n, "%s/%s%s", dir, rel, ext);
  return make_file_object(path, kd);
}
int64_t jc_tool_fm_getFileForInput(int64_t fm, int64_t loc, int64_t pkg, int64_t name) {
  void *fn = NULL;
  if (has_compiled(fm, "getFileForInput",
                   "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;)Ljavax/tools/FileObject;", &fn))
    return call_i64_3(fm, fn, loc, pkg, name);
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) return jc_tool_fm_getFileForInput(d, loc, pkg, name);
  int idx = loc_index(loc);
  char *dir = location_first_dir(fm, idx);
  char *pk = tool_to_utf8(pkg);
  char *nm = tool_to_utf8(name);
  if (!nm) return 0;
  char path[4096];
  if (pk && *pk) {
    char pkgpath[2048]; size_t k = 0;
    for (const char *q = pk; *q && k + 2 < sizeof pkgpath; q++) pkgpath[k++] = (*q == '.') ? '/' : *q;
    pkgpath[k] = 0;
    snprintf(path, sizeof path, "%s/%s/%s", dir, pkgpath, nm);
  } else {
    snprintf(path, sizeof path, "%s/%s", dir, nm);
  }
  if (!file_exists(path)) return 0;
  return make_file_object(path, kind_for_path(path));
}

int64_t jc_tool_fm_getFileForOutput(int64_t fm, int64_t loc, int64_t pkg, int64_t name, int64_t sibling) {
  (void)sibling;
  void *fn = NULL;
  if (has_compiled(fm, "getFileForOutput",
                   "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;", &fn))
    return call_i64_4(fm, fn, loc, pkg, name, sibling);
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) return jc_tool_fm_getFileForOutput(d, loc, pkg, name, sibling);
  int idx = loc_index(loc);
  char *dir = location_first_dir(fm, idx);
  char *pk = tool_to_utf8(pkg);
  char *nm = tool_to_utf8(name);
  if (!nm) return 0;
  char path[4096];
  if (pk && *pk) {
    char pkgpath[2048]; size_t k = 0;
    for (const char *q = pk; *q && k + 2 < sizeof pkgpath; q++) pkgpath[k++] = (*q == '.') ? '/' : *q;
    pkgpath[k] = 0;
    snprintf(path, sizeof path, "%s/%s/%s", dir, pkgpath, nm);
  } else {
    snprintf(path, sizeof path, "%s/%s", dir, nm);
  }
  return make_file_object(path, kind_for_path(path));
}

void jc_tool_fm_flush(int64_t fm) {
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) { jc_tool_fm_flush(d); return; }
  void *fn = NULL;
  if (has_compiled(fm, "flush", "()V", &fn)) ((void (*)(int64_t))fn)(fm);
}

void jc_tool_fm_close(int64_t fm) {
  int64_t d = 0;
  if (fm_is_forwarding(fm, &d)) { jc_tool_fm_close(d); return; }
  void *fn = NULL;
  if (has_compiled(fm, "close", "()V", &fn)) ((void (*)(int64_t))fn)(fm);
}

/* ---------------------------------------------------------- diagnostics */

typedef struct diag_state {
  int32_t kind;
  int32_t _pad;
  int64_t source;
  int64_t message;
  int64_t code;
  int64_t position;
  int64_t end_position;
  int64_t line;
  int64_t column;
} diag_state;

static const char *diag_code_for(int32_t kind, const char *msg) {
  if (!msg) return kind == 0 ? "compiler.err" : kind == 1 ? "compiler.warn" : "compiler.note";
  if (strstr(msg, "cannot find symbol")) return "compiler.err.cant.resolve.location";
  if (strstr(msg, "illegal start of expression")) return "compiler.err.illegal.start.of.expr";
  if (strstr(msg, "';' expected")) return "compiler.err.expected";
  if (strstr(msg, "reached end of file while parsing")) return "compiler.err.premature.eof";
  if (strstr(msg, "incompatible types")) return "compiler.err.prob.found.req";
  if (strstr(msg, "no suitable method found")) return "compiler.err.cant.apply.symbol";
  if (strstr(msg, "method does not override")) return "compiler.err.method.does.not.override.superclass";
  if (strstr(msg, "cannot be instantiated")) return "compiler.err.abstract.cant.be.instantiated";
  if (strstr(msg, "unreported exception")) return "compiler.err.unreported.exception.need.to.catch.or.throw";
  if (strstr(msg, "missing return statement")) return "compiler.err.missing.ret.stmt";
  if (strstr(msg, "non-static variable") || strstr(msg, "non-static method"))
    return "compiler.err.non-static.cant.be.ref";
  if (strstr(msg, "duplicate class")) return "compiler.err.duplicate.class";
  if (strstr(msg, "is public, should be declared in a file named")) return "compiler.err.class.public.should.be.in.file";
  if (strstr(msg, "is already defined")) return "compiler.err.already.defined";
  if (strstr(msg, "bad operand types")) return "compiler.err.bad.operand.type";
  if (strstr(msg, "unclosed string literal")) return "compiler.err.unclosed.str.lit";
  if (strstr(msg, "unclosed character literal")) return "compiler.err.unclosed.char.lit";
  if (strstr(msg, "not a statement")) return "compiler.err.not.stmt";
  if (strstr(msg, "package ") && strstr(msg, "does not exist")) return "compiler.err.doesnt.exist";
  if (strstr(msg, "cannot access")) return "compiler.err.cant.access";
  if (strstr(msg, "unchecked")) return "compiler.warn.unchecked";
  if (strstr(msg, "deprecat")) return "compiler.warn.has.been.deprecated";
  return kind == 0 ? "compiler.err" : kind == 1 ? "compiler.warn" : "compiler.note";
}

static char *diag_source_text(int64_t source, size_t *out_len) {
  if (out_len) *out_len = 0;
  if (!source) return NULL;
  char *path = fileobj_path(source);
  if (path) {
    size_t n = 0;
    char *data = read_file_all(path, &n);
    if (data) { if (out_len) *out_len = n; return data; }
  }
  int file_backed = 0;
  char *data = fileobj_content(source, &file_backed);
  if (!data) return NULL;
  if (out_len) *out_len = strlen(data);
  return data;
}

static void diag_positions_for(int64_t source, int64_t line, int64_t col,
                               int64_t *start, int64_t *end) {
  *start = -1;
  *end = -1;
  if (!source || line <= 0) return;
  size_t n = 0;
  char *data = diag_source_text(source, &n);
  if (!data) return;
  int64_t ln = 1, off = 0;
  while (off < (int64_t)n && ln < line) {
    if (data[off] == '\n') ln++;
    off++;
  }
  if (ln != line) return;
  if (col > 0) {
    int64_t s = off + (col - 1);
    if (s > (int64_t)n) s = (int64_t)n;
    *start = s;
    *end = s < (int64_t)n ? s + 1 : s;
  } else {
    *start = off;
    *end = off;
  }
}

static int64_t make_diag(int32_t kind, int64_t source, const char *msg, int64_t line, int64_t col) {
  int64_t o = new_obj("jc/CompilerDiagnostic");
  diag_state *st = (diag_state *)GC_MALLOC(sizeof(diag_state));
  st->kind = kind;
  st->source = source;
  st->message = tool_str_cstr(msg ? msg : "");
  st->code = tool_str_cstr(diag_code_for(kind, msg));
  diag_positions_for(source, line, col, &st->position, &st->end_position);
  st->line = line;
  st->column = col;
  *(diag_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

static diag_state *diag_of(int64_t o) {
  if (!o) throw_exc("java/lang/NullPointerException", "diagnostic");
  return *(diag_state **)((char *)(intptr_t)o + 8);
}

int64_t jc_tool_diag_getKind(int64_t o) { return jc_tool_diag_kind_const(diag_of(o)->kind); }
int64_t jc_tool_diag_getSource(int64_t o) { return diag_of(o)->source; }
int64_t jc_tool_diag_getPosition(int64_t o) { return diag_of(o)->position; }
int64_t jc_tool_diag_getEndPosition(int64_t o) { return diag_of(o)->end_position; }
int64_t jc_tool_diag_getLine(int64_t o) { return diag_of(o)->line; }
int64_t jc_tool_diag_getColumn(int64_t o) { return diag_of(o)->column; }
int64_t jc_tool_diag_getCode(int64_t o) { return diag_of(o)->code; }
int64_t jc_tool_diag_getMessage(int64_t o, int64_t locale) { (void)locale; return diag_of(o)->message; }

void jc_tool_diagcollector_init(int64_t o) {
  int64_t list = new_obj("java/util/ArrayList");
  jc_list_init(list);
  *(int64_t *)((char *)(intptr_t)o + 8) = list;
}

void jc_tool_diagcollector_report(int64_t o, int64_t diag) {
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  if (!list) { jc_tool_diagcollector_init(o); list = *(int64_t *)((char *)(intptr_t)o + 8); }
  jc_list_add(list, diag);
}

int64_t jc_tool_diagcollector_getDiagnostics(int64_t o) {
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  if (!list) { jc_tool_diagcollector_init(o); list = *(int64_t *)((char *)(intptr_t)o + 8); }
  return list;
}

void jc_tool_dl_report(int64_t listener, int64_t diag) {
  if (!listener) return;
  void *fn = NULL;
  if (has_compiled(listener, "report", "(Ljavax/tools/Diagnostic;)V", &fn)) {
    ((void (*)(int64_t, int64_t))fn)(listener, diag);
    return;
  }
  jc_class *k = jc_class_of(listener);
  if (k && (strcmp(k->name, "javax/tools/DiagnosticCollector") == 0 ||
            class_extends(k, "javax/tools/DiagnosticCollector"))) {
    jc_tool_diagcollector_report(listener, diag);
  }
}

/* --------------------------------------------------------- source parsing */

static int parse_int_after(const char *p, int *out) {
  int v = 0, n = 0;
  while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; n++; }
  if (n == 0) return 0;
  *out = v;
  return 1;
}

typedef struct parsed_diag {
  int kind;
  char *file;
  int line, col;
  char *msg;
  size_t msglen;
} parsed_diag;

typedef struct diag_parse_ctx {
  int64_t listener;
  int64_t out_writer;
  objlist *units;
} diag_parse_ctx;

static void pd_append(parsed_diag *d, const char *line) {
  size_t add = strlen(line);
  char *msg = (char *)GC_MALLOC(d->msglen + add + 2);
  if (d->msglen) memcpy(msg, d->msg, d->msglen);
  if (d->msglen > 0) msg[d->msglen++] = '\n';
  memcpy(msg + d->msglen, line, add);
  d->msglen += add;
  msg[d->msglen] = 0;
  d->msg = msg;
}

static int64_t source_unit_for(parsed_diag *d, objlist *units) {
  if (!d->file || !units) return 0;
  for (int i = 0; i < units->n; i++) {
    char *p = uri_path_of(jc_tool_fo_toUri(units->v[i]));
    if (p && (strcmp(p, d->file) == 0 || strstr(p, d->file) != NULL || strstr(d->file, p) != NULL))
      return units->v[i];
  }
  return 0;
}

static void flush_parsed_diag(diag_parse_ctx *ctx, parsed_diag *d) {
  int64_t src = source_unit_for(d, ctx->units);
  if (!src && d->file) src = make_file_object(d->file, 0);
  int64_t diag = make_diag(d->kind, src, d->msg ? d->msg : "", d->line, d->col);
  if (ctx->listener) {
    jc_tool_dl_report(ctx->listener, diag);
  } else if (ctx->out_writer) {
    char buf[8192];
    const char *kind = d->kind == 0 ? "error" : d->kind == 1 ? "warning" : "note";
    int n;
    if (d->file) n = snprintf(buf, sizeof buf, "%s:%d: %s: %s\n", d->file, d->line, kind, d->msg ? d->msg : "");
    else n = snprintf(buf, sizeof buf, "%s: %s\n", kind, d->msg ? d->msg : "");
    write_all_text(ctx->out_writer, buf, n);
  } else {
    const char *kind = d->kind == 0 ? "error" : d->kind == 1 ? "warning" : "note";
    if (d->file) fprintf(stderr, "%s:%d: %s: %s\n", d->file, d->line, kind, d->msg ? d->msg : "");
    else fprintf(stderr, "%s: %s\n", kind, d->msg ? d->msg : "");
  }
}

static void parse_javac_diagnostics(const char *err, size_t errlen, int64_t listener,
                                    int64_t out_writer, objlist *units) {
  diag_parse_ctx ctx = {0};
  ctx.listener = listener;
  ctx.out_writer = out_writer;
  ctx.units = units;
  int has_cur = 0;
  parsed_diag cur = {0};
  char *buf = (char *)GC_MALLOC(errlen + 1);
  memcpy(buf, err ? err : "", errlen);
  buf[errlen] = 0;
  char *p = buf;
  while (p && *p) {
    char *line = p;
    char *nl = strchr(p, '\n');
    if (nl) { *nl = 0; p = nl + 1; } else { p = NULL; }
    size_t ll = strlen(line);
    if (ll > 0 && line[ll - 1] == '\r') line[ll - 1] = 0;
    if (line[0] == 0) continue;
    if ((line[0] >= '0' && line[0] <= '9')) {
      char *q = line;
      while (*q >= '0' && *q <= '9') q++;
      if (strncmp(q, " error", 6) == 0 || strncmp(q, " warning", 8) == 0) continue;
    }
    int kind = -1;
    const char *marker = NULL;
    size_t marker_len = 0;
    const char *seps[] = {": error: ", ": warning: ", ": note: ", ": mandatory warning: "};
    int kinds[] = {0, 1, 3, 2};
    for (int si = 0; si < 4 && kind < 0; si++) {
      const char *m = strstr(line, seps[si]);
      if (m) { kind = kinds[si]; marker = m; marker_len = strlen(seps[si]); }
    }
    char *file = NULL;
    int lineno = 0, col = 0;
    char *msg = NULL;
    if (kind >= 0) {
      file = (char *)GC_MALLOC((size_t)(marker - line) + 1);
      memcpy(file, line, (size_t)(marker - line));
      file[marker - line] = 0;
      const char *m = marker;
      char *c1 = NULL;
      for (char *q = file; *q; q++) if (*q == ':') c1 = q;
      if (c1) {
        int v = 0;
        if (parse_int_after(c1 + 1, &v)) {
          lineno = v;
          char *c2 = NULL;
          for (char *q = file; q < c1; q++) if (*q == ':') c2 = q;
          if (c2) {
            int v2 = 0;
            if (parse_int_after(c2 + 1, &v2)) {
              col = lineno;
              lineno = v2;
              *c2 = 0;
            }
          }
          if (*c1 == ':') *c1 = 0;
        }
      }
      msg = (char *)(m + marker_len);
    } else if (strncmp(line, "error: ", 7) == 0) {
      kind = 0; msg = line + 7;
    } else if (strncmp(line, "warning: ", 9) == 0) {
      kind = 1; msg = line + 9;
    } else if (strncmp(line, "note: ", 6) == 0 || strncmp(line, "Note: ", 6) == 0) {
      kind = 3; msg = line + 6;
    } else if (has_cur) {
      const char *q = line;
      while (*q == ' ' || *q == '\t') q++;
      if (*q == '^') { cur.col = (int)(q - line) + 1; continue; }
      int detail = 0;
      if (line[0] == ' ' && line[1] == ' ') {
        if (strstr(line, "symbol:") || strstr(line, "location:") ||
            strstr(line, "required:") || strstr(line, "found:") ||
            strstr(line, "reason:") || strstr(line, "where ") ||
            strstr(line, "incompatible types") || strstr(line, "module "))
          detail = 1;
      }
      if (detail) { pd_append(&cur, line); continue; }
      continue;
    } else {
      continue;
    }
    if (has_cur) { flush_parsed_diag(&ctx, &cur); has_cur = 0; memset(&cur, 0, sizeof cur); }
    cur.kind = kind;
    cur.file = file;
    cur.line = lineno;
    cur.col = col;
    cur.msg = tool_dup_c(msg ? msg : "");
    cur.msglen = strlen(cur.msg);
    has_cur = 1;
  }
  if (has_cur) flush_parsed_diag(&ctx, &cur);
}

/* ------------------------------------------------------------ compiling */

typedef struct compile_result {
  int code;
  char *out;
  size_t outlen;
  char *err;
  size_t errlen;
} compile_result;

static void add_option_pair(strlist *args, const char *flag, const char *value) {
  sl_push_c(args, flag);
  sl_push_c(args, value);
}

static int has_opt(strlist *args, const char *opt) {
  for (int i = 0; i < args->n; i++) if (strcmp(args->v[i], opt) == 0) return 1;
  return 0;
}

static void copy_options_filtered(strlist *src, strlist *dst, int drop_ds) {
  for (int i = 0; i < src->n; i++) {
    char *a = src->v[i];
    if (drop_ds && (strcmp(a, "-d") == 0 || strcmp(a, "-s") == 0)) { i++; continue; }
    if (drop_ds && (strncmp(a, "-d", 2) == 0 && a[2] != 0 && strcmp(a, "-d") != 0)) continue;
    if (drop_ds && (strncmp(a, "-s", 2) == 0 && a[2] != 0 && strcmp(a, "-s") != 0)) continue;
    sl_push_c(dst, a);
  }
}

static char *join_paths(strlist *ps) {
  size_t total = 1;
  for (int i = 0; i < ps->n; i++) total += strlen(ps->v[i]) + 1;
  char *out = (char *)GC_MALLOC(total);
  out[0] = 0;
  for (int i = 0; i < ps->n; i++) {
    if (i > 0) strcat(out, ":");
    strcat(out, ps->v[i]);
  }
  return out;
}

static void add_location_option(strlist *args, int64_t fm, int idx, const char *opt, const char *existing) {
  if (has_opt(args, existing)) return;
  strlist ps = {0};
  fm_location_paths(fm, idx, &ps);
  if (ps.n > 0) add_option_pair(args, opt, join_paths(&ps));
}

static void walk_tree_collect(const char *base, const char *rel, objlist *out) {
  char path[4096];
  if (rel && *rel) snprintf(path, sizeof path, "%s/%s", base, rel);
  else snprintf(path, sizeof path, "%s", base);
  DIR *d = opendir(path);
  if (!d) return;
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    size_t n = (rel && *rel ? strlen(rel) + 1 : 0) + strlen(e->d_name) + 1;
    char *nr = (char *)GC_MALLOC(n);
    if (rel && *rel) snprintf(nr, n, "%s/%s", rel, e->d_name);
    else snprintf(nr, n, "%s", e->d_name);
    char full[4096];
    snprintf(full, sizeof full, "%s/%s", base, nr);
    struct stat st;
    if (stat(full, &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) walk_tree_collect(base, nr, out);
    else if (S_ISREG(st.st_mode)) ol_push(out, tool_str_cstr(nr));
  }
  closedir(d);
}

static void route_custom_outputs(int64_t fm, const char *tmp_out, const char *tmp_gen,
                                 objlist *units) {
  (void)units;
  if (!fm) return;
  objlist files = {0};
  walk_tree_collect(tmp_out, "", &files);
  for (int i = 0; i < files.n; i++) {
    char *rel = tool_to_utf8(files.v[i]);
    if (!rel) continue;
    size_t rl = strlen(rel);
    if (rl < 6 || strcmp(rel + rl - 6, ".class") != 0) continue;
    char *bin = (char *)GC_MALLOC(rl);
    size_t k = 0;
    for (size_t j = 0; j < rl - 6; j++) bin[k++] = rel[j] == '/' ? '.' : rel[j];
    bin[k] = 0;
    int64_t loc = jc_tool_stdloc_const(0);
    int64_t kind = jc_tool_jfo_kind_const(1);
    int64_t fo = jc_tool_fm_getJavaFileForOutput(fm, loc, tool_str_cstr(bin), kind, 0);
    if (!fo) continue;
    char full[4096];
    snprintf(full, sizeof full, "%s/%s", tmp_out, rel);
    size_t sz = 0;
    char *data = read_file_all(full, &sz);
    if (!data) continue;
    void *fn = NULL;
    if (has_compiled(fo, "openOutputStream", "()Ljava/io/OutputStream;", &fn)) {
      int64_t os = call_i64_0(fo, fn);
      write_all_int(os, (const uint8_t *)data, (int32_t)sz);
      void *cl = NULL;
      if (has_compiled(os, "close", "()V", &cl)) ((void (*)(int64_t))cl)(os);
      else jc_os_close(os);
    } else {
      char *path = fileobj_path(fo);
      if (path) write_file_all(path, data, sz);
    }
  }
  files.n = 0;
  walk_tree_collect(tmp_gen, "", &files);
  for (int i = 0; i < files.n; i++) {
    char *rel = tool_to_utf8(files.v[i]);
    if (!rel) continue;
    char full[4096];
    snprintf(full, sizeof full, "%s/%s", tmp_gen, rel);
    size_t sz = 0;
    char *data = read_file_all(full, &sz);
    if (!data) continue;
    int64_t loc = jc_tool_stdloc_const(1);
    int64_t fo = 0;
    size_t rl = strlen(rel);
    if (rl >= 5 && strcmp(rel + rl - 5, ".java") == 0) {
      char *bin = (char *)GC_MALLOC(rl);
      size_t k = 0;
      for (size_t j = 0; j < rl - 5; j++) bin[k++] = rel[j] == '/' ? '.' : rel[j];
      bin[k] = 0;
      fo = jc_tool_fm_getJavaFileForOutput(fm, loc, tool_str_cstr(bin), jc_tool_jfo_kind_const(0), 0);
    } else {
      fo = jc_tool_fm_getFileForOutput(fm, loc, tool_str_cstr(""), tool_str_cstr(rel), 0);
    }
    if (!fo) continue;
    void *fn = NULL;
    if (has_compiled(fo, "openOutputStream", "()Ljava/io/OutputStream;", &fn)) {
      int64_t os = call_i64_0(fo, fn);
      write_all_int(os, (const uint8_t *)data, (int32_t)sz);
      void *cl = NULL;
      if (has_compiled(os, "close", "()V", &cl)) ((void (*)(int64_t))cl)(os);
      else jc_os_close(os);
    } else {
      char *path = fileobj_path(fo);
      if (path) write_file_all(path, data, sz);
    }
  }
}

static task_state *task_of(int64_t o) {
  if (!o) throw_exc("java/lang/NullPointerException", "task");
  return *(task_state **)((char *)(intptr_t)o + 8);
}

static compile_result compile_task(task_state *ts) {
  compile_result cr = {0};
  char tmp[1024];
  temp_dir_create(tmp, sizeof tmp);
  char src_tmp[4096], out_tmp[4096], gen_tmp[4096];
  snprintf(src_tmp, sizeof src_tmp, "%s/src", tmp);
  snprintf(out_tmp, sizeof out_tmp, "%s/out", tmp);
  snprintf(gen_tmp, sizeof gen_tmp, "%s/gen", tmp);
  mkdir_p(src_tmp);
  mkdir_p(out_tmp);
  mkdir_p(gen_tmp);

  int custom_fm = fm_has_compiled_output(ts->file_manager);
  strlist args = {0};
  sl_push_c(&args, (char *)find_javac());
  copy_options_filtered(&ts->options, &args, custom_fm);
  if (custom_fm) {
    add_option_pair(&args, "-d", out_tmp);
    add_option_pair(&args, "-s", gen_tmp);
  } else {
    if (!has_opt(&args, "-d")) {
      strlist loc = {0};
      fm_location_paths(ts->file_manager, 0, &loc);
      if (loc.n > 0) add_option_pair(&args, "-d", loc.v[0]);
    }
    if (!has_opt(&args, "-s")) {
      strlist loc = {0};
      fm_location_paths(ts->file_manager, 1, &loc);
      if (loc.n > 0) add_option_pair(&args, "-s", loc.v[0]);
    }
  }
  add_location_option(&args, ts->file_manager, 2, "-cp", "-cp");
  if (!has_opt(&args, "-classpath")) add_location_option(&args, ts->file_manager, 2, "-classpath", "-classpath");
  add_location_option(&args, ts->file_manager, 3, "-sourcepath", "-sourcepath");
  add_location_option(&args, ts->file_manager, 4, "-processorpath", "-processorpath");
  add_location_option(&args, ts->file_manager, 5, "--processor-module-path", "--processor-module-path");
  if (ts->modules.n > 0 && !has_opt(&args, "--add-modules")) {
    size_t total = 1;
    for (int i = 0; i < ts->modules.n; i++) total += strlen(ts->modules.v[i]) + 1;
    char *mods = (char *)GC_MALLOC(total);
    mods[0] = 0;
    for (int i = 0; i < ts->modules.n; i++) {
      if (i > 0) strcat(mods, ",");
      strcat(mods, ts->modules.v[i]);
    }
    add_option_pair(&args, "--add-modules", mods);
  }

  strlist source_paths = {0};
  for (int i = 0; i < ts->units.n; i++) {
    int64_t fo = ts->units.v[i];
    if (!fo) continue;
    char *uri_path = uri_path_of(jc_tool_fo_toUri(fo));
    int file_backed = 0;
    char *content = fileobj_content(fo, &file_backed);
    int has_override = has_compiled(fo, "getCharContent", "(Z)Ljava/lang/CharSequence;", NULL) != 0;
    if (file_backed && uri_path && file_exists(uri_path) && !has_override) {
      sl_push_c(&source_paths, uri_path);
      continue;
    }
    if (!content) content = tool_dup_c("");
    const char *base = uri_path && *uri_path ? uri_path : NULL;
    char rel[4096];
    if (base) {
      while (*base == '/') base++;
      snprintf(rel, sizeof rel, "%s", base);
    } else {
      snprintf(rel, sizeof rel, "Unit%d.java", i + 1);
    }
    if (strstr(rel, "..") != NULL) {
      const char *bn = strrchr(uri_path ? uri_path : "", '/');
      snprintf(rel, sizeof rel, "Unit%d%s", i + 1, bn ? bn : ".java");
    }
    char path[4096];
    snprintf(path, sizeof path, "%s/%s", src_tmp, rel);
    write_file_all(path, content, strlen(content));
    sl_push_c(&source_paths, path);
  }
  for (int i = 0; i < source_paths.n; i++) sl_push_c(&args, source_paths.v[i]);
  sl_push(&args, NULL);

  char *out = NULL, *err = NULL;
  size_t outlen = 0, errlen = 0;
  int code = 0;
  run_command_capture(args.v, &out, &outlen, &err, &errlen, &code);
  cr.code = code;
  cr.out = out;
  cr.outlen = outlen;
  cr.err = err;
  cr.errlen = errlen;

  parse_javac_diagnostics(err, errlen, ts->listener, ts->out_writer, &ts->units);
  if (outlen > 0 && ts->out_writer && ts->listener) {
    write_all_text(ts->out_writer, out, (int32_t)outlen);
  }

  if (code == 0 && custom_fm) {
    route_custom_outputs(ts->file_manager, out_tmp, gen_tmp, &ts->units);
  }
  rm_rf(tmp);
  return cr;
}

int64_t jc_tool_new_compiler(void) {
  int64_t o = new_obj("com/sun/tools/javac/api/JavacTool");
  return o;
}

int64_t jc_tool_get_system_compiler(void) {
  static int64_t compiler = 0;
  if (!compiler) compiler = jc_tool_new_compiler();
  return compiler;
}

int64_t jc_tool_get_tool_loader(void) { return 0; }
int64_t jc_tool_get_system_doc_tool(void) {
  static int64_t tool = 0;
  if (!tool) tool = new_obj("jdk/javadoc/internal/api/JavadocTool");
  return tool;
}

int64_t jc_tool_compiler_name(int64_t self) { (void)self; return tool_str_cstr("javac"); }
int32_t jc_tool_isSupportedOption(int64_t self, int64_t option) {
  (void)self;
  char *opt = tool_to_utf8(option);
  if (!opt || !*opt) return -1;
  int arity = -1;
  if (strcmp(opt, "-classpath") == 0 || strcmp(opt, "-cp") == 0 ||
      strcmp(opt, "-sourcepath") == 0 || strcmp(opt, "-bootclasspath") == 0 ||
      strcmp(opt, "-extdirs") == 0 || strcmp(opt, "-endorseddirs") == 0 ||
      strcmp(opt, "-d") == 0 || strcmp(opt, "-s") == 0 || strcmp(opt, "-h") == 0 ||
      strcmp(opt, "-encoding") == 0 || strcmp(opt, "-source") == 0 ||
      strcmp(opt, "-target") == 0 || strcmp(opt, "--release") == 0 ||
      strcmp(opt, "-processor") == 0 || strcmp(opt, "-processorpath") == 0 ||
      strcmp(opt, "-implicit") == 0 || strcmp(opt, "-locale") == 0 ||
      strcmp(opt, "--module-path") == 0 || strcmp(opt, "-p") == 0 ||
      strcmp(opt, "--add-modules") == 0 || strcmp(opt, "--add-exports") == 0 ||
      strcmp(opt, "--add-opens") == 0 || strcmp(opt, "-J") == 0 ||
      strcmp(opt, "-Xlint") == 0 || strcmp(opt, "-Xmaxerrs") == 0 ||
      strcmp(opt, "-Xmaxwarns") == 0 || strcmp(opt, "-Xstdout") == 0 ||
      strcmp(opt, "-Xplugin") == 0) arity = 1;
  else if (strcmp(opt, "-g") == 0 || strcmp(opt, "-nowarn") == 0 ||
      strcmp(opt, "-verbose") == 0 || strcmp(opt, "-deprecation") == 0 ||
      strcmp(opt, "-version") == 0 || strcmp(opt, "--version") == 0 ||
      strcmp(opt, "-help") == 0 || strcmp(opt, "--help") == 0 ||
      strcmp(opt, "-X") == 0 || strcmp(opt, "-Werror") == 0 ||
      strcmp(opt, "-parameters") == 0 || strcmp(opt, "-proc:none") == 0 ||
      strcmp(opt, "-proc:only") == 0 || strcmp(opt, "-proc:full") == 0 ||
      strcmp(opt, "-full") == 0 || strcmp(opt, "-Xdiags:verbose") == 0 ||
      strncmp(opt, "-Xlint:", 7) == 0) arity = 0;
  return arity;
}

int64_t jc_tool_source_versions(int64_t self) {
  (void)self;
  int64_t set = new_obj("java/util/LinkedHashSet");
  jc_hashset_init(set);
  for (int i = 0; i < SRCVER_COUNT; i++) jc_set_add(set, jc_sourceversion_const(i));
  return set;
}

int32_t jc_tool_compiler_run(int64_t self, int64_t in, int64_t out_stream, int64_t err_stream, int64_t args_arr) {
  (void)self; (void)in;
  if (!jc_host_javac_available()) {
    return jc_native_compile_args_streams(args_arr, out_stream, err_stream);
  }
  strlist args = {0};
  sl_push_c(&args, (char *)find_javac());
  read_string_array(args_arr, &args);
  sl_push(&args, NULL);
  char *out = NULL, *err = NULL;
  size_t outlen = 0, errlen = 0;
  int code = 0;
  run_command_capture(args.v, &out, &outlen, &err, &errlen, &code);
  if (out_stream && outlen > 0) write_all_int(out_stream, (const uint8_t *)out, (int32_t)outlen);
  if (err_stream && errlen > 0) write_all_int(err_stream, (const uint8_t *)err, (int32_t)errlen);
  return code;
}

int64_t jc_tool_compiler_getTask(int64_t self, int64_t writer, int64_t fm, int64_t listener,
                                 int64_t options, int64_t classes, int64_t units) {
  (void)self;
  int64_t o = new_obj("com/sun/tools/javac/api/JavacTaskImpl");
  task_state *st = (task_state *)GC_MALLOC(sizeof(task_state));
  read_iterable_strings(options, &st->options);
  read_iterable_strings(classes, &st->classes);
  read_iterable_objs(units, &st->units);
  st->out_writer = writer;
  st->file_manager = fm;
  st->listener = listener;
  *(task_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

int64_t jc_tool_task_call(int64_t self) {
  task_state *st = task_of(self);
  jc_class *bool_cls = jc_class_for_name("java/lang/Boolean");
  if (st->processors != 0 || !jc_host_javac_available()) {
    int ok = 0;
    if (jc_native_task_run(st, &ok)) {
      return jc_box(bool_cls, ok ? 1 : 0);
    }
  }
  compile_result r = compile_task(st);
  return jc_box(bool_cls, r.code == 0 ? 1 : 0);
}

void jc_tool_task_setProcessors(int64_t self, int64_t processors) {
  task_of(self)->processors = processors;
}
void jc_tool_task_setLocale(int64_t self, int64_t locale) {
  task_of(self)->locale = locale;
}
void jc_tool_task_addModules(int64_t self, int64_t modules) {
  read_iterable_strings(modules, &task_of(self)->modules);
}

static int64_t empty_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  jc_list_init(l);
  return l;
}

int64_t jc_tool_task_parse(int64_t self) {
  task_state *st = task_of(self);
  if (st && st->units.n > 0) return jc_native_task_parse(st);
  return empty_list();
}
int64_t jc_tool_task_analyze(int64_t self) {
  task_state *st = task_of(self);
  if (st && st->units.n > 0) return jc_native_task_analyze(st);
  return empty_list();
}
int64_t jc_tool_task_generate(int64_t self) {
  task_state *st = task_of(self);
  (void)compile_task(st);
  return empty_list();
}
int64_t jc_tool_task_getElements(int64_t self) { (void)self; return new_obj("javax/lang/model/util/Elements"); }
int64_t jc_tool_task_getTypes(int64_t self) { (void)self; return new_obj("javax/lang/model/util/Types"); }
int64_t jc_tool_task_getTaskListeners(int64_t self) { (void)self; return empty_list(); }
void jc_tool_task_addTaskListener(int64_t self, int64_t listener) { (void)self; (void)listener; }

/* ------------------------------------------------------------ javac Main */

static int compile_args_with_pw(int64_t args_arr, int64_t pw_out, int64_t pw_err) {
  if (!jc_host_javac_available()) {
    return jc_native_main_compile(args_arr, pw_out, pw_err);
  }
  strlist args = {0};
  sl_push_c(&args, (char *)find_javac());
  read_string_array(args_arr, &args);
  sl_push(&args, NULL);
  char *out = NULL, *err = NULL;
  size_t outlen = 0, errlen = 0;
  int code = 0;
  run_command_capture(args.v, &out, &outlen, &err, &errlen, &code);
  if (pw_out && outlen > 0) write_all_text(pw_out, out, (int32_t)outlen);
  if (pw_err && errlen > 0) write_all_text(pw_err, err, (int32_t)errlen);
  else if (!pw_err && errlen > 0) fwrite(err, 1, errlen, stderr);
  return code;
}

int32_t jc_tool_main_compile(int64_t args_arr) {
  return compile_args_with_pw(args_arr, 0, 0);
}
int32_t jc_tool_main_compile_pw(int64_t args_arr, int64_t pw) {
  return compile_args_with_pw(args_arr, 0, pw);
}
int32_t jc_tool_main_compile_pw2(int64_t args_arr, int64_t pw_out, int64_t pw_err) {
  return compile_args_with_pw(args_arr, pw_out, pw_err);
}
void jc_tool_main_main(int64_t args_arr) {
  int32_t rc = jc_tool_main_compile(args_arr);
  if (rc != 0) jc_exit(rc);
}

/* ------------------------------------------------------- processor APIs */

static int64_t annotation_value(int64_t obj, const char *anno_name) {
  jc_class *k = jc_class_of(obj);
  jc_class *anno = jc_class_for_name(anno_name);
  if (!k || !anno) return 0;
  int64_t a = jc_class_getAnnotation((int64_t)(intptr_t)k, (int64_t)(intptr_t)anno);
  if (!a) return 0;
  return *(int64_t *)((char *)(intptr_t)a + 8);
}

static int64_t string_set_from_array(int64_t arr) {
  int64_t set = new_obj("java/util/LinkedHashSet");
  jc_hashset_init(set);
  if (arr) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) if (slots[i]) jc_set_add(set, slots[i]);
  }
  return set;
}

int64_t jc_tool_processor_supportedTypes(int64_t self) {
  void *fn = NULL;
  if (has_compiled(self, "getSupportedAnnotationTypes", "()Ljava/util/Set;", &fn))
    return call_i64_0(self, fn);
  int64_t v = annotation_value(self, "javax/annotation/processing/SupportedAnnotationTypes");
  return string_set_from_array(v);
}

int64_t jc_tool_processor_supportedOptions(int64_t self) {
  void *fn = NULL;
  if (has_compiled(self, "getSupportedOptions", "()Ljava/util/Set;", &fn))
    return call_i64_0(self, fn);
  int64_t v = annotation_value(self, "javax/annotation/processing/SupportedOptions");
  return string_set_from_array(v);
}

int64_t jc_tool_processor_supportedSourceVersion(int64_t self) {
  void *fn = NULL;
  if (has_compiled(self, "getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;", &fn))
    return call_i64_0(self, fn);
  int64_t v = annotation_value(self, "javax/annotation/processing/SupportedSourceVersion");
  if (v) return v;
  return jc_sourceversion_const(6);
}

void jc_tool_processor_init(int64_t self, int64_t env) {
  if (env == 0) { throw_exc("java/lang/NullPointerException", "Tool provided null ProcessingEnvironment"); return; }
  void *fn = NULL;
  if (has_compiled(self, "init", "(Ljavax/annotation/processing/ProcessingEnvironment;)V", &fn)) {
    ((void (*)(int64_t, int64_t))fn)(self, env);
    return;
  }
  *(int64_t *)((char *)(intptr_t)self + 8) = env;
}

int32_t jc_tool_processor_isInitialized(int64_t self) {
  return *(int64_t *)((char *)(intptr_t)self + 8) != 0;
}

int32_t jc_tool_processor_process(int64_t self, int64_t annos, int64_t round) {
  void *fn = NULL;
  if (has_compiled(self, "process",
                   "(Ljava/util/Set;Ljavax/annotation/processing/RoundEnvironment;)Z", &fn)) {
    return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(self, annos, round) != 0;
  }
  return 0;
}

int64_t jc_tool_processor_completions(int64_t self, int64_t el, int64_t am, int64_t ex, int64_t val) {
  void *fn = NULL;
  if (has_compiled(self, "getCompletions",
      "(Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;Ljavax/lang/model/element/ExecutableElement;Ljava/lang/String;)Ljava/lang/Iterable;", &fn))
    return call_i64_4(self, fn, el, am, ex, val);
  return empty_list();
}

int64_t jc_tool_trees_instance(int64_t env) {
  (void)env;
  return new_obj("com/sun/source/util/Trees");
}
/* ----------------------------------------------------- model stubs */

static int64_t model_elemkind_const(int32_t idx);
static int64_t model_typekind_const(int32_t idx);
static int64_t model_empty_list(void);
static int64_t model_empty_set(void);
static int64_t model_empty_map(void);
static int64_t model_new_type_str(const char *s, int32_t kind);

static int64_t model_new_name_str(const char *s) {
  int64_t o = new_obj("jc/NameImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = tool_str_cstr(s ? s : "");
  return o;
}

int64_t jc_model_new_name(int64_t cs) {
  if (cs == 0) return model_new_name_str("");
  char *s = tool_to_utf8(cs);
  return model_new_name_str(s ? s : "");
}

static int64_t model_new_type_str(const char *s, int32_t kind) {
  int64_t o = new_obj("jc/TypeMirrorImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = tool_str_cstr(s ? s : "java.lang.Object");
  *(int32_t *)((char *)(intptr_t)o + 16) = kind;
  return o;
}

int64_t jc_model_new_type(int64_t ignored) {
  (void)ignored;
  return model_new_type_str("java.lang.Object", 12);
}

static int64_t model_new_element_str(const char *simple, const char *qualified, int32_t kind) {
  int64_t o = new_obj("jc/ElementImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = tool_str_cstr(simple ? simple : "");
  *(int64_t *)((char *)(intptr_t)o + 16) = tool_str_cstr(qualified ? qualified : (simple ? simple : ""));
  *(int32_t *)((char *)(intptr_t)o + 24) = kind;
  return o;
}

int64_t jc_model_new_element(int64_t self) {
  if (self != 0) {
    jc_class *k = jc_class_of(self);
    if (k && strcmp(k->name, "jc/ElementImpl") == 0) {
      int64_t s = *(int64_t *)((char *)(intptr_t)self + 8);
      int64_t q = *(int64_t *)((char *)(intptr_t)self + 16);
      int32_t kd = *(int32_t *)((char *)(intptr_t)self + 24);
      return model_new_element_str(tool_to_utf8(s), tool_to_utf8(q), kd);
    }
  }
  return model_new_element_str("", "", 2);
}

static int64_t model_empty_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  jc_list_init(l);
  return l;
}

static int64_t model_empty_set(void) {
  int64_t s = new_obj("java/util/LinkedHashSet");
  jc_hashset_init(s);
  return s;
}

static int64_t model_empty_map(void) {
  int64_t m = new_obj("java/util/HashMap");
  jc_map_init(m);
  return m;
}

int64_t jc_model_null_1(int64_t self) { (void)self; return 0; }
int64_t jc_model_null_2(int64_t self, int64_t a) { (void)self; (void)a; return 0; }
int64_t jc_model_null2(int64_t self, int64_t a, int64_t b) { (void)self; (void)a; (void)b; return 0; }
int32_t jc_model_zero_1(int64_t self) { (void)self; return 0; }
int32_t jc_model_zero_2(int64_t self, int64_t a) { (void)self; (void)a; return 0; }
int32_t jc_model_zero2(int64_t self, int64_t a, int64_t b) { (void)self; (void)a; (void)b; return 0; }
int32_t jc_model_zero3(int64_t self, int64_t a, int64_t b, int64_t c) {
  (void)self; (void)a; (void)b; (void)c; return 0;
}
void jc_model_noop2(int64_t a, int64_t b) { (void)a; (void)b; }
void jc_model_noop3(int64_t a, int64_t b, int64_t c) { (void)a; (void)b; (void)c; }
void jc_model_noop4(int64_t a, int64_t b, int64_t c, int64_t d) { (void)a; (void)b; (void)c; (void)d; }
void jc_model_noop5(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e) {
  (void)a; (void)b; (void)c; (void)d; (void)e;
}

int64_t jc_model_empty_anno_array(int64_t self) {
  (void)self;
  jc_class *ak = jc_class_for_name("[Ljava/lang/annotation/Annotation;");
  if (!ak) return 0;
  return (int64_t)(intptr_t)jc_newarray(ak, 0, 8);
}

int64_t jc_model_element_asType(int64_t self) { (void)self; return model_new_type_str("java.lang.Object", 12); }
int64_t jc_model_element_getKind(int64_t self) { (void)self; return model_elemkind_const(2); }
int64_t jc_model_type_getKind(int64_t self) {
  if (self != 0) {
    jc_class *k = jc_class_of(self);
    if (k && strcmp(k->name, "jc/TypeMirrorImpl") == 0) {
      int32_t kd = *(int32_t *)((char *)(intptr_t)self + 16);
      return model_typekind_const(kd);
    }
  }
  return model_typekind_const(12);
}

int64_t jc_model_element_simpleName(int64_t self) {
  if (self != 0) {
    jc_class *k = jc_class_of(self);
    if (k && strcmp(k->name, "jc/ElementImpl") == 0) {
      char *s = tool_to_utf8(*(int64_t *)((char *)(intptr_t)self + 8));
      return model_new_name_str(s ? s : "");
    }
  }
  return model_new_name_str("");
}

int64_t jc_model_qualifiedName(int64_t self) {
  if (self != 0) {
    jc_class *k = jc_class_of(self);
    if (k && strcmp(k->name, "jc/ElementImpl") == 0) {
      char *s = tool_to_utf8(*(int64_t *)((char *)(intptr_t)self + 16));
      return model_new_name_str(s ? s : "");
    }
  }
  return model_new_name_str("");
}

int64_t jc_model_get_return_type(int64_t self) { (void)self; return model_new_type_str("void", 8); }

int64_t jc_model_toString(int64_t self) {
  if (self == 0) return tool_str_cstr("null");
  jc_class *k = jc_class_of(self);
  if (k && strcmp(k->name, "jc/NameImpl") == 0) {
    int64_t s = *(int64_t *)((char *)(intptr_t)self + 8);
    return s ? s : tool_str_cstr("");
  }
  if (k && strcmp(k->name, "jc/TypeMirrorImpl") == 0) {
    int64_t s = *(int64_t *)((char *)(intptr_t)self + 8);
    return s ? s : tool_str_cstr("java.lang.Object");
  }
  if (k && strcmp(k->name, "jc/ElementImpl") == 0) {
    int64_t s = *(int64_t *)((char *)(intptr_t)self + 16);
    if (!s) s = *(int64_t *)((char *)(intptr_t)self + 8);
    return s ? s : tool_str_cstr("");
  }
  if (k && strcmp(k->name, "jc/CompletionImpl") == 0) {
    int64_t s = *(int64_t *)((char *)(intptr_t)self + 8);
    return s ? s : tool_str_cstr("");
  }
  return jc_obj_toString(self);
}

int32_t jc_model_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (!self || !other) return 0;
  int64_t a = jc_model_toString(self);
  int64_t b = jc_model_toString(other);
  return jc_str_equals(a, b);
}

int32_t jc_model_hashCode(int64_t self) {
  if (!self) return 0;
  return jc_str_hashCode(jc_model_toString(self));
}

int64_t jc_model_name_toString(int64_t self) {
  if (!self) return tool_str_cstr("");
  int64_t s = *(int64_t *)((char *)(intptr_t)self + 8);
  return s ? s : tool_str_cstr("");
}

int32_t jc_model_name_length(int64_t self) {
  int64_t s = jc_model_name_toString(self);
  return s ? jc_str_length(s) : 0;
}

int32_t jc_model_name_charAt(int64_t self, int32_t idx) {
  int64_t s = jc_model_name_toString(self);
  return s ? jc_str_charAt(s, idx) : 0;
}

int64_t jc_model_name_subSequence(int64_t self, int32_t begin, int32_t end) {
  int64_t s = jc_model_name_toString(self);
  if (!s) return model_new_name_str("");
  int64_t sub = jc_str_substring(s, begin, end);
  return model_new_name_str(tool_to_utf8(sub));
}

int32_t jc_model_name_contentEquals(int64_t self, int64_t other) {
  if (!self || !other) return 0;
  const char *a = NULL, *b = NULL;
  jc_class *ko = jc_class_of(other);
  if (ko && strcmp(ko->name, "jc/NameImpl") == 0) {
    b = tool_to_utf8(*(int64_t *)((char *)(intptr_t)other + 8));
  } else {
    b = tool_to_utf8(other);
  }
  a = tool_to_utf8(jc_model_name_toString(self));
  return a && b && strcmp(a, b) == 0;
}

int32_t jc_model_name_hashCode(int64_t self) {
  int64_t s = jc_model_name_toString(self);
  return s ? jc_str_hashCode(s) : 0;
}

int64_t jc_model_element_simpleName_1(int64_t a) { return jc_model_element_simpleName(a); }
int64_t jc_model_element_simpleName_2(int64_t a, int64_t b) { (void)a; return jc_model_element_simpleName(b); }
int64_t jc_model_sourceversion_latest(int64_t self) { (void)self; return jc_sourceversion_const(21); }
int64_t jc_model_locale_default(int64_t self) { (void)self; return jc_locale_getDefault(); }

int64_t jc_model_new_messager(int64_t self) { (void)self; return new_obj("javax/annotation/processing/Messager"); }
int64_t jc_model_new_filer(int64_t self) { (void)self; return new_obj("javax/annotation/processing/Filer"); }
int64_t jc_model_new_elements(int64_t self) { (void)self; return new_obj("javax/lang/model/util/Elements"); }
int64_t jc_model_new_types(int64_t self) { (void)self; return new_obj("javax/lang/model/util/Types"); }

int64_t jc_model_completion_of2(int64_t value, int64_t message) {
  int64_t o = new_obj("jc/CompletionImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = value;
  *(int64_t *)((char *)(intptr_t)o + 16) = message;
  return o;
}

int64_t jc_model_completion_of1(int64_t value) {
  int64_t o = new_obj("jc/CompletionImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = value;
  *(int64_t *)((char *)(intptr_t)o + 16) = 0;
  return o;
}

int64_t jc_model_completion_value(int64_t self) {
  if (!self) return 0;
  return *(int64_t *)((char *)(intptr_t)self + 8);
}
int64_t jc_model_completion_message(int64_t self) {
  if (!self) return 0;
  return *(int64_t *)((char *)(intptr_t)self + 16);
}

static const char *elemkind_names[] = {
    "PACKAGE", "ENUM", "CLASS", "ANNOTATION_TYPE", "INTERFACE",
    "ENUM_CONSTANT", "FIELD", "PARAMETER", "LOCAL_VARIABLE", "EXCEPTION_PARAMETER",
    "METHOD", "CONSTRUCTOR", "STATIC_INIT", "INSTANCE_INIT", "TYPE_PARAMETER",
    "OTHER", "RESOURCE_VARIABLE", "MODULE", "RECORD", "RECORD_COMPONENT", "BINDING_VARIABLE"};
#define ELEMKIND_COUNT 21
static int64_t g_elemkinds[ELEMKIND_COUNT];

static int64_t model_elemkind_const(int32_t idx) {
  if (idx < 0 || idx >= ELEMKIND_COUNT) return 0;
  return enum_const("javax/lang/model/element/ElementKind", elemkind_names[idx], idx, &g_elemkinds[idx]);
}
int64_t jc_model_elemkind_const(int32_t idx) { return model_elemkind_const(idx); }
int64_t jc_model_elemkind_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/lang/model/element/ElementKind;"), ELEMKIND_COUNT, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < ELEMKIND_COUNT; i++) slots[i] = model_elemkind_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_model_elemkind_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) for (int i = 0; i < ELEMKIND_COUNT; i++) if (strcmp(s, elemkind_names[i]) == 0) return model_elemkind_const(i);
  throw_exc("java/lang/IllegalArgumentException", "No enum constant ElementKind");
  return 0;
}
int32_t jc_model_elemkind_isClass(int64_t o) { int32_t v = jc_enum_ordinal(o); return v == 1 || v == 2 || v == 3 || v == 4; }
int32_t jc_model_elemkind_isInterface(int64_t o) { int32_t v = jc_enum_ordinal(o); return v == 3 || v == 4; }
int32_t jc_model_elemkind_isDeclared(int64_t o) { int32_t v = jc_enum_ordinal(o); return v == 1 || v == 2 || v == 3 || v == 4 || v == 18 || v == 19; }
int32_t jc_model_elemkind_isField(int64_t o) { int32_t v = jc_enum_ordinal(o); return v == 5 || v == 6; }
int32_t jc_model_elemkind_isExec(int64_t o) { int32_t v = jc_enum_ordinal(o); return v == 10 || v == 11; }
int32_t jc_model_elemkind_isInit(int64_t o) { int32_t v = jc_enum_ordinal(o); return v == 12 || v == 13; }
int32_t jc_model_elemkind_isVar(int64_t o) {
  int32_t v = jc_enum_ordinal(o);
  return v == 5 || v == 7 || v == 8 || v == 9 || v == 16 || v == 19;
}

static const char *typekind_names[] = {
    "BOOLEAN", "BYTE", "SHORT", "INT", "LONG", "CHAR", "FLOAT", "DOUBLE",
    "VOID", "NONE", "NULL", "ARRAY", "DECLARED", "ERROR", "TYPEVAR", "WILDCARD",
    "PACKAGE", "EXECUTABLE", "OTHER", "UNION", "INTERSECTION", "MODULE"};
#define TYPEKIND_COUNT 22
static int64_t g_typekinds[TYPEKIND_COUNT];
static int64_t model_typekind_const(int32_t idx) {
  if (idx < 0 || idx >= TYPEKIND_COUNT) return 0;
  return enum_const("javax/lang/model/type/TypeKind", typekind_names[idx], idx, &g_typekinds[idx]);
}
int64_t jc_model_typekind_const(int32_t idx) { return model_typekind_const(idx); }
int64_t jc_model_typekind_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/lang/model/type/TypeKind;"), TYPEKIND_COUNT, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < TYPEKIND_COUNT; i++) slots[i] = model_typekind_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_model_typekind_valueOf(int64_t name) {
  char *s = tool_to_utf8(name);
  if (s) for (int i = 0; i < TYPEKIND_COUNT; i++) if (strcmp(s, typekind_names[i]) == 0) return model_typekind_const(i);
  throw_exc("java/lang/IllegalArgumentException", "No enum constant TypeKind");
  return 0;
}
int32_t jc_model_typekind_isPrimitive(int64_t o) {
  int32_t v = jc_enum_ordinal(o);
  return v >= 0 && v <= 7;
}

/* Arity-suffixed wrappers for shared model stub symbols. */
int64_t jc_model_empty_list_1(int64_t a) { (void)a; return model_empty_list(); }
int64_t jc_model_empty_list_2(int64_t a, int64_t b) { (void)a; (void)b; return model_empty_list(); }
int64_t jc_model_empty_set_1(int64_t a) { (void)a; return model_empty_set(); }
int64_t jc_model_empty_set_2(int64_t a, int64_t b) { (void)a; (void)b; return model_empty_set(); }
int64_t jc_model_empty_map_1(int64_t a) { (void)a; return model_empty_map(); }
int64_t jc_model_empty_map_2(int64_t a, int64_t b) { (void)a; (void)b; return model_empty_map(); }
int64_t jc_model_new_type_1(int64_t a) { (void)a; return model_new_type_str("java.lang.Object", 12); }
int64_t jc_model_new_type_2(int64_t a, int64_t b) { (void)a; (void)b; return model_new_type_str("java.lang.Object", 12); }
int64_t jc_model_new_type_3(int64_t a, int64_t b, int64_t c) { (void)a; (void)b; (void)c; return model_new_type_str("java.lang.Object", 12); }
int64_t jc_model_new_element_1(int64_t a) { return jc_model_new_element(a); }
int64_t jc_model_new_element_2(int64_t a, int64_t b) {
  (void)a;
  if (!b) return model_new_element_str("", "", 2);
  jc_class *k = jc_class_of(b);
  if (k && strcmp(k->name, "jc/ElementImpl") == 0) return jc_model_new_element(b);
  char *s = tool_to_utf8(b);
  return model_new_element_str(s ? s : "", s ? s : "", 2);
}
int64_t jc_model_toString_1(int64_t a) { return jc_model_toString(a); }
int64_t jc_model_toString_2(int64_t a, int64_t b) {
  if (b) return jc_model_toString(b);
  return jc_model_toString(a);
}
int64_t jc_model_new_name_2(int64_t a, int64_t b) { (void)a; return jc_model_new_name(b); }
int64_t jc_model_empty_anno_array_1(int64_t a) { return jc_model_empty_anno_array(a); }
int64_t jc_model_empty_anno_array_2(int64_t a, int64_t b) { (void)b; return jc_model_empty_anno_array(a); }

int64_t jc_model_null_3(int64_t a, int64_t b, int64_t c) { (void)a; (void)b; (void)c; return 0; }
int64_t jc_model_null_4(int64_t a, int64_t b, int64_t c, int64_t d) { (void)a; (void)b; (void)c; (void)d; return 0; }
int64_t jc_model_null_5(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e) {
  (void)a; (void)b; (void)c; (void)d; (void)e; return 0;
}
int64_t jc_model_new_type_4(int64_t a, int64_t b, int64_t c, int64_t d) {
  (void)a; (void)b; (void)c; (void)d; return model_new_type_str("java.lang.Object", 12);
}

/* Base (super-call) wrappers for methods on runtime-provided classes whose
   compiled subclasses may override and call super. g_super_obj suppresses
   only the override lookup on the receiver itself. */
#define BASE_I64_1(fn) int64_t fn##_base(int64_t a) { int64_t p=g_super_obj; g_super_obj=a; int64_t r=fn(a); g_super_obj=p; return r; }
#define BASE_I64_2(fn) int64_t fn##_base(int64_t a, int64_t b) { int64_t p=g_super_obj; g_super_obj=a; int64_t r=fn(a,b); g_super_obj=p; return r; }
#define BASE_I64_3(fn) int64_t fn##_base(int64_t a, int64_t b, int64_t c) { int64_t p=g_super_obj; g_super_obj=a; int64_t r=fn(a,b,c); g_super_obj=p; return r; }
#define BASE_I64_4(fn) int64_t fn##_base(int64_t a, int64_t b, int64_t c, int64_t d) { int64_t p=g_super_obj; g_super_obj=a; int64_t r=fn(a,b,c,d); g_super_obj=p; return r; }
#define BASE_I64_5(fn) int64_t fn##_base(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e) { int64_t p=g_super_obj; g_super_obj=a; int64_t r=fn(a,b,c,d,e); g_super_obj=p; return r; }
#define BASE_I32_1(fn) int32_t fn##_base(int64_t a) { int64_t p=g_super_obj; g_super_obj=a; int32_t r=fn(a); g_super_obj=p; return r; }
#define BASE_I32_2(fn) int32_t fn##_base(int64_t a, int64_t b) { int64_t p=g_super_obj; g_super_obj=a; int32_t r=fn(a,b); g_super_obj=p; return r; }
#define BASE_I32_3(fn) int32_t fn##_base(int64_t a, int64_t b, int64_t c) { int64_t p=g_super_obj; g_super_obj=a; int32_t r=fn(a,b,c); g_super_obj=p; return r; }
#define BASE_VOID_1(fn) void fn##_base(int64_t a) { int64_t p=g_super_obj; g_super_obj=a; fn(a); g_super_obj=p; }
#define BASE_VOID_2(fn) void fn##_base(int64_t a, int64_t b) { int64_t p=g_super_obj; g_super_obj=a; fn(a,b); g_super_obj=p; }
#define BASE_VOID_3(fn) void fn##_base(int64_t a, int64_t b, int64_t c) { int64_t p=g_super_obj; g_super_obj=a; fn(a,b,c); g_super_obj=p; }

BASE_I64_1(jc_tool_fo_toUri)
BASE_I64_1(jc_tool_fo_getName)
BASE_I64_1(jc_tool_fo_openInputStream)
BASE_I64_1(jc_tool_fo_openOutputStream)
BASE_I64_2(jc_tool_fo_openReader)
BASE_I64_2(jc_tool_fo_getCharContent)
BASE_I64_1(jc_tool_fo_openWriter)
BASE_I64_1(jc_tool_fo_getLastModified)
BASE_I32_1(jc_tool_fo_delete)
BASE_I64_1(jc_tool_fo_toString)
BASE_I64_1(jc_tool_jfo_getKind)
BASE_I32_3(jc_tool_jfo_isNameCompatible)
BASE_I64_1(jc_tool_jfo_getNestingKind)
BASE_I64_1(jc_tool_jfo_getAccessLevel)
BASE_I64_2(jc_tool_fm_getClassLoader)
BASE_I64_5(jc_tool_fm_list)
BASE_I64_3(jc_tool_fm_inferBinaryName)
BASE_I32_3(jc_tool_fm_isSameFile)
BASE_I32_3(jc_tool_fm_handleOption)
BASE_I32_2(jc_tool_fm_hasLocation)
BASE_I64_4(jc_tool_fm_getJavaFileForInput)
BASE_I64_5(jc_tool_fm_getJavaFileForOutput)
BASE_I64_4(jc_tool_fm_getFileForInput)
BASE_I64_5(jc_tool_fm_getFileForOutput)
BASE_VOID_1(jc_tool_fm_flush)
BASE_VOID_1(jc_tool_fm_close)
BASE_I32_2(jc_tool_isSupportedOption)
BASE_I64_2(jc_tool_sfm_getJavaFileObjectsFromFiles)
BASE_I64_2(jc_tool_sfm_getJavaFileObjects_files)
BASE_I64_2(jc_tool_sfm_getJavaFileObjectsFromStrings)
BASE_I64_2(jc_tool_sfm_getJavaFileObjects_strings)
BASE_I64_2(jc_tool_sfm_getJavaFileObjectsFromPaths)
BASE_I64_2(jc_tool_sfm_getJavaFileObjects_pathArr)
BASE_VOID_3(jc_tool_sfm_setLocation)
BASE_VOID_3(jc_tool_sfm_setLocationFromPaths)
BASE_I64_2(jc_tool_sfm_getLocation)
BASE_I64_2(jc_tool_sfm_getLocationAsPaths)
BASE_I64_1(jc_tool_processor_supportedOptions)
BASE_I64_1(jc_tool_processor_supportedTypes)
BASE_I64_1(jc_tool_processor_supportedSourceVersion)
BASE_VOID_2(jc_tool_processor_init)
BASE_I32_3(jc_tool_processor_process)
BASE_I64_5(jc_tool_processor_completions)
BASE_I32_1(jc_tool_processor_isInitialized)
