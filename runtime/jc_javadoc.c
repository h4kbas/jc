/* In-process compiler fallback, annotation processing pipeline, javadoc
   Doclet/DocumentationTool execution and real javax.lang.model objects.
   It shares the source model with a lightweight Java parser so tools that
   call compiler/documentation APIs do not require a host javac/javadoc child
   process.  Host javac remains the fallback for full-language features when
   it is installed. */
#include "jc.h"
#include "jc_javac_internal.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

/* Public runtime helpers implemented in jc_javac.c. */
int64_t jc_tool_modifier_const(int32_t idx);
int64_t jc_model_elemkind_const(int32_t idx);
int64_t jc_tool_nesting_const(int32_t idx);
int64_t jc_tool_fo_getName(int64_t o);
int64_t jc_tool_fo_getCharContent(int64_t o, int64_t ignore);
int64_t jc_tool_fo_openWriter(int64_t o);
int64_t jc_tool_stdloc_const(int32_t idx);
int64_t jc_tool_jfo_kind_const(int32_t idx);
int64_t jc_tool_fm_getFileForOutput(int64_t fm, int64_t loc, int64_t pkg, int64_t name, int64_t sibling);
int64_t jc_tool_fm_getJavaFileForOutput(int64_t fm, int64_t loc, int64_t clsName, int64_t kind, int64_t sibling);
int64_t jc_tool_sfm_getLocation(int64_t fm, int64_t loc);
int64_t jc_sourceversion_const(int32_t ord);
void jc_tool_dl_report(int64_t listener, int64_t diag);
void jc_tool_processor_init(int64_t self, int64_t env);
int32_t jc_tool_processor_process(int64_t self, int64_t annos, int64_t round);
int64_t jc_tool_processor_supportedTypes(int64_t self);

#ifndef _WIN32
#include <unistd.h>
#define DOC_MKDIR(p, m) mkdir(p, m)
#else
#include <direct.h>
#define DOC_MKDIR(p, m) _mkdir(p)
#endif

static int64_t dstr_n(const char *b, size_t n) {
  return jc_string_from_utf8(b ? b : "", (int32_t)n);
}
static int64_t dstr(const char *b) { return dstr_n(b ? b : "", b ? strlen(b) : 0); }

static char *dutf8(int64_t s) {
  if (!s) return NULL;
  jc_class *k = jc_class_of(s);
  if (k && strcmp(k->name, "jc/NameImpl") == 0) s = *(int64_t *)((char *)(intptr_t)s + 8);
  else if (k && strcmp(k->name, "java/lang/String") != 0) s = jc_obj_toString(s);
  if (!s) return NULL;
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

static char *ddup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void throw_exc(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int class_is(jc_class *k, const char *name) {
  for (jc_class *c = k; c; c = c->super)
    if (strcmp(c->name, name) == 0) return 1;
  return 0;
}

/* --------------------------------------------------------- growable arrays */
typedef struct dstrs { char **v; int n, cap; } dstrs;
static void ds_push(dstrs *l, char *s) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 8;
    char **nv = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
    if (l->n) memcpy(nv, l->v, sizeof(char *) * (size_t)l->n);
    l->v = nv; l->cap = cap;
  }
  l->v[l->n++] = s;
}
static void ds_pushc(dstrs *l, const char *s) { ds_push(l, ddup(s ? s : "")); }

typedef struct dints { int *v; int n, cap; } dints;
static void di_push(dints *l, int x) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 8;
    int *nv = (int *)GC_MALLOC(sizeof(int) * (size_t)cap);
    if (l->n) memcpy(nv, l->v, sizeof(int) * (size_t)l->n);
    l->v = nv; l->cap = cap;
  }
  l->v[l->n++] = x;
}

typedef struct dptrs { void **v; int n, cap; } dptrs;
static void dp_push(dptrs *l, void *p) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 8;
    void **nv = (void **)GC_MALLOC(sizeof(void *) * (size_t)cap);
    if (l->n) memcpy(nv, l->v, sizeof(void *) * (size_t)l->n);
    l->v = nv; l->cap = cap;
  }
  l->v[l->n++] = p;
}

static int64_t new_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  if (l) jc_list_init(l);
  return l;
}
static int64_t new_set(void) {
  int64_t l = new_obj("java/util/LinkedHashSet");
  if (l) jc_hashset_init(l);
  return l;
}
static int64_t new_map(void) {
  int64_t l = new_obj("java/util/HashMap");
  if (l) jc_map_init(l);
  return l;
}
static void list_add(int64_t l, int64_t v) { if (l && v) jc_list_add(l, v); }

/* Reflection helpers for compiled Java callbacks. */
static void *method_fn(int64_t obj, const char *name, const char *desc) {
  if (!obj) return NULL;
  return jc_reflect_method_fn(jc_class_of(obj), name, desc);
}
static int call0(int64_t obj, const char *name, const char *desc, int64_t *out) {
  void *fn = method_fn(obj, name, desc);
  if (!fn) return 0;
  int64_t v = ((int64_t (*)(int64_t))fn)(obj);
  if (out) *out = v;
  return 1;
}
static int call1(int64_t obj, const char *name, const char *desc, int64_t a, int64_t *out) {
  void *fn = method_fn(obj, name, desc);
  if (!fn) return 0;
  int64_t v = ((int64_t (*)(int64_t, int64_t))fn)(obj, a);
  if (out) *out = v;
  return 1;
}
static int call2(int64_t obj, const char *name, const char *desc, int64_t a, int64_t b, int64_t *out) {
  void *fn = method_fn(obj, name, desc);
  if (!fn) return 0;
  int64_t v = ((int64_t (*)(int64_t, int64_t, int64_t))fn)(obj, a, b);
  if (out) *out = v;
  return 1;
}
static int call3(void *fn, int64_t obj, int64_t a, int64_t b, int64_t c, int64_t *out) {
  if (!fn) return 0;
  int64_t v = ((int64_t (*)(int64_t, int64_t, int64_t, int64_t))fn)(obj, a, b, c);
  if (out) *out = v;
  return 1;
}

static int64_t iterable_iter(int64_t obj) {
  if (!obj) return 0;
  int64_t it = 0;
  if (call0(obj, "iterator", "()Ljava/util/Iterator;", &it)) return it;
  jc_class *iface = jc_class_for_name("java/lang/Iterable");
  if (iface) {
    void *p = jc_itab_lookup_opt(jc_class_of(obj), iface, "iterator", "()Ljava/util/Iterator;");
    if (p) return ((int64_t (*)(int64_t))p)(obj);
  }
  return 0;
}
static int iter_next_obj(int64_t it, int64_t *out) {
  if (!it) return 0;
  int has = 0;
  void *fn = method_fn(it, "hasNext", "()Z");
  if (fn) has = ((int32_t (*)(int64_t))fn)(it) != 0;
  else has = jc_iter_hasNext(it) != 0;
  if (!has) return 0;
  fn = method_fn(it, "next", "()Ljava/lang/Object;");
  if (fn) *out = ((int64_t (*)(int64_t))fn)(it);
  else *out = jc_iter_next(it);
  return 1;
}
static void read_objects(int64_t iterable, dptrs *out) {
  int64_t it = iterable_iter(iterable);
  if (!it) return;
  int64_t v;
  while (iter_next_obj(it, &v)) dp_push(out, (void *)(intptr_t)v);
}
static void read_strings(int64_t iterable, dstrs *out) {
  dptrs objs = {0};
  read_objects(iterable, &objs);
  for (int i = 0; i < objs.n; i++) ds_push(out, dutf8((int64_t)(intptr_t)objs.v[i]));
}

/* ------------------------------------------------------------- enum helpers */
static int64_t doc_enum_const(const char *cls, const char *name, int32_t ord, int64_t *cache) {
  if (cache && *cache) return *cache;
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum *en = (jc_enum *)(intptr_t)o;
  en->name = (jc_string *)(intptr_t)dstr(name);
  en->ordinal = ord;
  if (cache) *cache = o;
  return o;
}

static const char *doc_tree_kind_names[] = {
    "ATTRIBUTE", "AUTHOR", "CODE", "COMMENT", "DEPRECATED", "DOC_COMMENT",
    "DOC_ROOT", "DOC_TYPE", "END_ELEMENT", "ENTITY", "ERRONEOUS", "ESCAPE",
    "EXCEPTION", "HIDDEN", "IDENTIFIER", "INDEX", "INHERIT_DOC", "LINK",
    "LINK_PLAIN", "LITERAL", "PARAM", "PROVIDES", "REFERENCE", "RETURN",
    "SEE", "SERIAL", "SERIAL_DATA", "SERIAL_FIELD", "SINCE", "SNIPPET",
    "SPEC", "START_ELEMENT", "SYSTEM_PROPERTY", "SUMMARY", "TEXT", "THROWS",
    "UNKNOWN_BLOCK_TAG", "UNKNOWN_INLINE_TAG", "USES", "VALUE", "VERSION", "OTHER"};
#define DOC_TREE_KIND_COUNT 42
static int64_t g_treekinds[DOC_TREE_KIND_COUNT];
int64_t jc_doc_treekind_const(int32_t idx) {
  if (idx < 0 || idx >= DOC_TREE_KIND_COUNT) idx = 41;
  return doc_enum_const("com/sun/source/doctree/DocTree$Kind", doc_tree_kind_names[idx], idx, &g_treekinds[idx]);
}
int64_t jc_doc_treekind_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Lcom/sun/source/doctree/DocTree$Kind;"), DOC_TREE_KIND_COUNT, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < DOC_TREE_KIND_COUNT; i++) slots[i] = jc_doc_treekind_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_doc_treekind_valueOf(int64_t name) {
  char *s = dutf8(name);
  for (int i = 0; s && i < DOC_TREE_KIND_COUNT; i++)
    if (strcmp(s, doc_tree_kind_names[i]) == 0) return jc_doc_treekind_const(i);
  throw_exc("java/lang/IllegalArgumentException", "No enum constant DocTree.Kind");
  return 0;
}

static const char *doc_opt_kind_names[] = {"EXTENDED", "STANDARD", "OTHER"};
static int64_t g_optkinds[3];
int64_t jc_doc_optkind_const(int32_t idx) {
  if (idx < 0 || idx >= 3) idx = 2;
  return doc_enum_const("jdk/javadoc/doclet/Doclet$Option$Kind", doc_opt_kind_names[idx], idx, &g_optkinds[idx]);
}
int64_t jc_doc_optkind_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljdk/javadoc/doclet/Doclet$Option$Kind;"), 3, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 3; i++) slots[i] = jc_doc_optkind_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_doc_optkind_valueOf(int64_t name) {
  char *s = dutf8(name);
  for (int i = 0; s && i < 3; i++) if (strcmp(s, doc_opt_kind_names[i]) == 0) return jc_doc_optkind_const(i);
  throw_exc("java/lang/IllegalArgumentException", "No enum constant Doclet.Option.Kind");
  return 0;
}

static const char *doc_mode_names[] = {"API", "ALL"};
static int64_t g_docmodes[2];
int64_t jc_doc_modemode_const(int32_t idx) {
  if (idx < 0 || idx >= 2) idx = 0;
  return doc_enum_const("jdk/javadoc/doclet/DocletEnvironment$ModuleMode", doc_mode_names[idx], idx, &g_docmodes[idx]);
}
int64_t jc_doc_modemode_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljdk/javadoc/doclet/DocletEnvironment$ModuleMode;"), 2, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 2; i++) slots[i] = jc_doc_modemode_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_doc_modemode_valueOf(int64_t name) {
  char *s = dutf8(name);
  for (int i = 0; s && i < 2; i++) if (strcmp(s, doc_mode_names[i]) == 0) return jc_doc_modemode_const(i);
  throw_exc("java/lang/IllegalArgumentException", "No enum constant DocletEnvironment.ModuleMode");
  return 0;
}

static const char *doc_attr_names[] = {"EMPTY", "UNQUOTED", "SINGLE", "DOUBLE"};
static int64_t g_docattrs[4];
int64_t jc_doc_attrkind_const(int32_t idx) {
  if (idx < 0 || idx >= 4) idx = 0;
  return doc_enum_const("com/sun/source/doctree/AttributeTree$ValueKind", doc_attr_names[idx], idx, &g_docattrs[idx]);
}
int64_t jc_proc_attrkind_values(void);
int64_t jc_doc_attrkind_enum_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Lcom/sun/source/doctree/AttributeTree$ValueKind;"), 4, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int i = 0; i < 4; i++) slots[i] = jc_doc_attrkind_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_doc_attrkind_enum_valueOf(int64_t name) {
  char *s = dutf8(name);
  for (int i = 0; s && i < 4; i++) if (strcmp(s, doc_attr_names[i]) == 0) return jc_doc_attrkind_const(i);
  throw_exc("java/lang/IllegalArgumentException", "No enum constant AttributeTree.ValueKind");
  return 0;
}

/* ------------------------------------------------------------ source lexer */
enum {
  TK_EOF = 0, TK_IDENT, TK_STRING, TK_CHAR, TK_NUM, TK_SYM, TK_DOC
};
typedef struct dtok {
  int type;
  char *text;
  int start, end, line, col;
} dtok;

typedef struct dlex {
  dtok *v;
  int n, cap;
} dlex;

static void lex_push(dlex *l, int type, const char *s, size_t len, int start, int end, int line, int col) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 128;
    dtok *nv = (dtok *)GC_MALLOC(sizeof(dtok) * (size_t)cap);
    if (l->n) memcpy(nv, l->v, sizeof(dtok) * (size_t)l->n);
    l->v = nv; l->cap = cap;
  }
  dtok *t = &l->v[l->n++];
  t->type = type;
  t->text = (char *)GC_MALLOC(len + 1);
  if (len) memcpy(t->text, s, len);
  t->text[len] = 0;
  t->start = start; t->end = end; t->line = line; t->col = col;
}

static int is_ident_start(int c) { return c == '_' || c == '$' || isalpha((unsigned char)c) || c >= 0x80; }
static int is_ident_part(int c) { return is_ident_start(c) || isdigit((unsigned char)c); }

static void doc_lex(const char *src, size_t n, dlex *out) {
  size_t i = 0;
  int line = 1, col = 1;
  while (i < n) {
    unsigned char c = (unsigned char)src[i];
    if (c == '\n') { i++; line++; col = 1; continue; }
    if (c == '\r') { i++; continue; }
    if (c == ' ' || c == '\t' || c == '\f') { i++; col++; continue; }
    if (c == '/' && i + 1 < n && src[i + 1] == '/') {
      while (i < n && src[i] != '\n') { i++; col++; }
      continue;
    }
    if (c == '/' && i + 1 < n && src[i + 1] == '*') {
      int isdoc = i + 2 < n && src[i + 2] == '*';
      int sline = line, scol = col;
      size_t start = i;
      i += 2; col += 2;
      while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
        if (src[i] == '\n') { line++; col = 1; } else col++;
        i++;
      }
      if (i + 1 < n) { i += 2; col += 2; }
      if (isdoc) lex_push(out, TK_DOC, src + start, i - start, (int)start, (int)i, sline, scol);
      continue;
    }
    int sline = line, scol = col;
    size_t start = i;
    if (is_ident_start(c)) {
      i++;
      while (i < n && is_ident_part((unsigned char)src[i])) i++;
      col += (int)(i - start);
      lex_push(out, TK_IDENT, src + start, i - start, (int)start, (int)i, sline, scol);
      continue;
    }
    if (isdigit(c)) {
      i++;
      while (i < n && (isalnum((unsigned char)src[i]) || src[i] == '_' || src[i] == '.')) i++;
      col += (int)(i - start);
      lex_push(out, TK_NUM, src + start, i - start, (int)start, (int)i, sline, scol);
      continue;
    }
    if (c == '"') {
      i++;
      while (i < n) {
        if (src[i] == '\\' && i + 1 < n) { i += 2; col += 2; continue; }
        if (src[i] == '"') { i++; col++; break; }
        if (src[i] == '\n') { line++; col = 1; i++; continue; }
        i++; col++;
      }
      lex_push(out, TK_STRING, src + start, i - start, (int)start, (int)i, sline, scol);
      continue;
    }
    if (c == '\'') {
      i++;
      while (i < n) {
        if (src[i] == '\\' && i + 1 < n) { i += 2; col += 2; continue; }
        if (src[i] == '\'') { i++; col++; break; }
        if (src[i] == '\n') { line++; col = 1; i++; continue; }
        i++; col++;
      }
      lex_push(out, TK_CHAR, src + start, i - start, (int)start, (int)i, sline, scol);
      continue;
    }
    /* multi-char symbols used by the parser/emitter */
    const char *two = NULL;
    if (i + 1 < n) {
      char a = src[i], b = src[i + 1];
      if ((a == '=' && (b == '=' || b == '>')) || (a == '!' && b == '=') ||
          (a == '<' && (b == '=' || b == '<')) || (a == '>' && (b == '=' || b == '>')) ||
          (a == '+' && (b == '+' || b == '=')) || (a == '-' && (b == '-' || b == '=')) ||
          (a == '*' && b == '=') || (a == '/' && b == '=') || (a == '%' && b == '=') ||
          (a == '&' && (b == '&' || b == '=')) || (a == '|' && (b == '|' || b == '=')) ||
          (a == '^' && b == '=') || (a == ':' && b == ':')) two = src + i;
    }
    if (two) {
      i += 2; col += 2;
      lex_push(out, TK_SYM, src + start, 2, (int)start, (int)i, sline, scol);
    } else {
      i++; col++;
      lex_push(out, TK_SYM, src + start, 1, (int)start, (int)i, sline, scol);
    }
  }
  lex_push(out, TK_EOF, "", 0, (int)n, (int)n, line, col);
}

/* ---------------------------------------------------------- doc model types */
typedef struct doc_node doc_node;
typedef struct doc_elem doc_elem;
typedef struct doc_ctx doc_ctx;
typedef struct doc_file doc_file;

struct doc_node {
  int kind;
  char *text;
  char *text2;       /* tag name / parameter name / signature */
  int start, end;
  doc_elem *owner;
  doc_node **children;
  int nchildren;
  doc_node **tags;
  int ntags;
  doc_node *first;
  doc_node *parent;
  int flag;
  int64_t jobj;
};

struct doc_elem {
  int magic;
  int kind;           /* ElementKind ordinal */
  char *simple;
  char *qualified;
  char *doc;
  doc_elem *enclosing;
  doc_elem **children;
  int nchildren;
  int mods;           /* bit mask of Java modifier bits */
  char *type_name;
  char *super_name;
  dstrs interfaces;
  dstrs annotations;
  doc_elem **params;
  int nparams;
  dstrs thrown;
  doc_node *tree;
  int64_t jobj;
  int64_t file_obj;
  doc_ctx *ctx;
  int start, end;
  int is_package;
  int is_type;
  int is_member;
  int is_record;
  int is_enum;
};

struct doc_file {
  char *path;
  int64_t file_obj;
  char *content;
  doc_elem **types;
  int ntypes;
};

struct doc_ctx {
  doc_elem **elems;
  int nelems, cap_elems;
  doc_elem **types;
  int ntypes, cap_types;
  doc_elem **packages;
  int npackages, cap_packages;
  doc_elem **roots;
  int nroots, cap_roots;
  doc_file *files;
  int nfiles;
  int64_t file_manager;
  int64_t listener;
  int64_t out_writer;
  int64_t locale;
  task_state *task;
  int source_version;
  int errors;
  void *proc_ctx;     /* jc_proc_ctx* when running processors */
  void *doc_task;     /* doc_task_state* when running javadoc */
};

static void ctx_add_elem(doc_ctx *ctx, doc_elem *e) {
  if (ctx->nelems == ctx->cap_elems) {
    int cap = ctx->cap_elems ? ctx->cap_elems * 2 : 32;
    doc_elem **nv = (doc_elem **)GC_MALLOC(sizeof(doc_elem *) * (size_t)cap);
    if (ctx->nelems) memcpy(nv, ctx->elems, sizeof(doc_elem *) * (size_t)ctx->nelems);
    ctx->elems = nv; ctx->cap_elems = cap;
  }
  ctx->elems[ctx->nelems++] = e;
}
static void ctx_add_type(doc_ctx *ctx, doc_elem *e) {
  ctx_add_elem(ctx, e);
  if (ctx->ntypes == ctx->cap_types) {
    int cap = ctx->cap_types ? ctx->cap_types * 2 : 16;
    doc_elem **nv = (doc_elem **)GC_MALLOC(sizeof(doc_elem *) * (size_t)cap);
    if (ctx->ntypes) memcpy(nv, ctx->types, sizeof(doc_elem *) * (size_t)ctx->ntypes);
    ctx->types = nv; ctx->cap_types = cap;
  }
  ctx->types[ctx->ntypes++] = e;
}
static void ctx_add_pkg(doc_ctx *ctx, doc_elem *e) {
  ctx_add_elem(ctx, e);
  if (ctx->npackages == ctx->cap_packages) {
    int cap = ctx->cap_packages ? ctx->cap_packages * 2 : 8;
    doc_elem **nv = (doc_elem **)GC_MALLOC(sizeof(doc_elem *) * (size_t)cap);
    if (ctx->npackages) memcpy(nv, ctx->packages, sizeof(doc_elem *) * (size_t)ctx->npackages);
    ctx->packages = nv; ctx->cap_packages = cap;
  }
  ctx->packages[ctx->npackages++] = e;
}
static void ctx_add_root(doc_ctx *ctx, doc_elem *e) {
  if (ctx->nroots == ctx->cap_roots) {
    int cap = ctx->cap_roots ? ctx->cap_roots * 2 : 8;
    doc_elem **nv = (doc_elem **)GC_MALLOC(sizeof(doc_elem *) * (size_t)cap);
    if (ctx->nroots) memcpy(nv, ctx->roots, sizeof(doc_elem *) * (size_t)ctx->nroots);
    ctx->roots = nv; ctx->cap_roots = cap;
  }
  ctx->roots[ctx->nroots++] = e;
}
static void elem_add_child(doc_elem *e, doc_elem *c) {
  doc_elem **nv = (doc_elem **)GC_MALLOC(sizeof(doc_elem *) * (size_t)(e->nchildren + 1));
  if (e->nchildren) memcpy(nv, e->children, sizeof(doc_elem *) * (size_t)e->nchildren);
  nv[e->nchildren++] = c;
  e->children = nv;
  c->enclosing = e;
}
static void node_add_child(doc_node *n, doc_node *c) {
  doc_node **nv = (doc_node **)GC_MALLOC(sizeof(doc_node *) * (size_t)(n->nchildren + 1));
  if (n->nchildren) memcpy(nv, n->children, sizeof(doc_node *) * (size_t)n->nchildren);
  nv[n->nchildren++] = c;
  n->children = nv;
  c->parent = n;
}
static void node_add_tag(doc_node *n, doc_node *c) {
  doc_node **nv = (doc_node **)GC_MALLOC(sizeof(doc_node *) * (size_t)(n->ntags + 1));
  if (n->ntags) memcpy(nv, n->tags, sizeof(doc_node *) * (size_t)n->ntags);
  nv[n->ntags++] = c;
  n->tags = nv;
  c->parent = n;
}

static doc_elem *new_elem(doc_ctx *ctx, int kind, const char *simple, const char *qualified) {
  doc_elem *e = (doc_elem *)GC_MALLOC(sizeof(doc_elem));
  e->magic = 0x4a43444f;
  e->kind = kind;
  e->simple = ddup(simple ? simple : "");
  e->qualified = ddup(qualified ? qualified : (simple ? simple : ""));
  e->type_name = ddup("java.lang.Object");
  e->ctx = ctx;
  return e;
}
static doc_elem *new_ns_elem(doc_ctx *ctx, int kind, const char *simple) {
  doc_elem *e = new_elem(ctx, kind, simple, simple);
  return e;
}

static char *strip_doc_comment(const char *raw) {
  if (!raw) return ddup("");
  size_t n = strlen(raw);
  const char *p = raw;
  const char *end = raw + n;
  if (n >= 3 && p[0] == '/' && p[1] == '*' && p[2] == '*') p += 3;
  if (end - p >= 2 && p[end - p - 2] == '*' && p[end - p - 1] == '/') end -= 2;
  char *out = (char *)GC_MALLOC(n + 1);
  size_t o = 0;
  int at_line_start = 1;
  while (p < end) {
    const char *line_start = p;
    while (p < end && *p != '\n') p++;
    const char *line_end = p;
    if (p < end && *p == '\n') p++;
    while (line_start < line_end && (*line_start == ' ' || *line_start == '\t' || *line_start == '\r')) line_start++;
    if (line_start < line_end && *line_start == '*') {
      line_start++;
      if (line_start < line_end && *line_start == ' ') line_start++;
    }
    while (line_end > line_start && (line_end[-1] == ' ' || line_end[-1] == '\t' || line_end[-1] == '\r')) line_end--;
    if (o > 0) out[o++] = '\n';
    size_t len = (size_t)(line_end - line_start);
    memcpy(out + o, line_start, len);
    o += len;
    at_line_start = 1;
  }
  (void)at_line_start;
  out[o] = 0;
  while (o > 0 && out[o - 1] == '\n') out[--o] = 0;
  const char *lead = out;
  while (*lead == '\n') lead++;
  if (lead != out) memmove(out, lead, strlen(lead) + 1);
  return out;
}

static doc_node *new_dnode(int kind, const char *text, int start, int end) {
  doc_node *n = (doc_node *)GC_MALLOC(sizeof(doc_node));
  n->kind = kind;
  n->text = text ? ddup(text) : NULL;
  n->start = start; n->end = end;
  return n;
}

static char *trim_copy(const char *s, size_t n) {
  while (n && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) { s++; n--; }
  while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
  char *out = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(out, s, n);
  out[n] = 0;
  return out;
}

static void parse_doc_tree(doc_elem *e) {
  const char *raw = e->doc ? e->doc : "";
  doc_node *root = new_dnode(5 /* DOC_COMMENT */, NULL, e->start, e->end);
  root->owner = e;
  e->tree = root;
  doc_node *text = new_dnode(34 /* TEXT */, "", e->start, e->end);
  text->owner = e;
  text->start = e->start; text->end = e->end;
  const char *p = raw;
  size_t blen = 0;
  char *body = (char *)GC_MALLOC(strlen(raw) + 1);
  while (*p) {
    const char *line = p;
    while (*p && *p != '\n') p++;
    const char *le = p;
    if (*p == '\n') p++;
    while (line < le && (*line == ' ' || *line == '\t')) line++;
    if (line < le && *line == '@') {
      const char *q = line + 1;
      const char *ts = q;
      while (q < le && (isalnum((unsigned char)*q) || *q == '-')) q++;
      char *tag = trim_copy(ts, (size_t)(q - ts));
      const char *rest = q;
      while (rest < le && (*rest == ' ' || *rest == '\t')) rest++;
      int kind = 36; /* UNKNOWN_BLOCK_TAG */
      if (strcmp(tag, "author") == 0) kind = 1;
      else if (strcmp(tag, "deprecated") == 0) kind = 4;
      else if (strcmp(tag, "param") == 0) kind = 20;
      else if (strcmp(tag, "return") == 0) kind = 23;
      else if (strcmp(tag, "see") == 0) kind = 24;
      else if (strcmp(tag, "since") == 0) kind = 28;
      else if (strcmp(tag, "throws") == 0) kind = 35;
      else if (strcmp(tag, "exception") == 0) kind = 12;
      else if (strcmp(tag, "version") == 0) kind = 40;
      doc_node *bn = new_dnode(kind, NULL, e->start, e->end);
      bn->owner = e;
      bn->text2 = tag;
      const char *bodyp = rest;
      if (kind == 20 || kind == 35 || kind == 12) {
        const char *ns = bodyp;
        while (bodyp < le && *bodyp && *bodyp != ' ' && *bodyp != '\t') bodyp++;
        bn->text = trim_copy(ns, (size_t)(bodyp - ns));
        while (bodyp < le && (*bodyp == ' ' || *bodyp == '\t')) bodyp++;
      }
      doc_node *desc = new_dnode(34 /* TEXT */, trim_copy(bodyp, (size_t)(le - bodyp)), e->start, e->end);
      desc->owner = e;
      node_add_child(bn, desc);
      node_add_tag(root, bn);
    } else {
      memcpy(body + blen, line, (size_t)(le - line));
      blen += (size_t)(le - line);
      body[blen++] = '\n';
    }
  }
  body[blen] = 0;
  char *bt = trim_copy(body, blen);
  root->text = ddup(bt);
  /* first sentence: up to first '.', '!' or '?' followed by whitespace/end */
  size_t m = 0;
  while (bt[m] && bt[m] != '.' && bt[m] != '!' && bt[m] != '?') m++;
  if (bt[m]) m++;
  doc_node *fs = new_dnode(34 /* TEXT */, trim_copy(bt, m), e->start, e->end);
  fs->owner = e;
  root->first = fs;
  const char *restp = bt + m;
  while (*restp == ' ' || *restp == '\t' || *restp == '\n' || *restp == '\r') restp++;
  if (*restp) {
    text->text = trim_copy(restp, strlen(restp));
    node_add_child(root, text);
  }
}

/* --------------------------------------------------------- structural parser */
typedef struct dparse {
  dlex lx;
  int pos;
  doc_ctx *ctx;
  const char *src;
  size_t srclen;
  char *package_name;
  char *pending_doc;
  int pending_start, pending_end;
  int errors;
} dparse;

static dtok *pt(dparse *p) { return &p->lx.v[p->pos]; }
static dtok *ptn(dparse *p, int n) {
  int i = p->pos + n;
  if (i >= p->lx.n) i = p->lx.n - 1;
  return &p->lx.v[i];
}
static int tok_is(dparse *p, const char *s) { return strcmp(pt(p)->text, s) == 0; }
static int tok_is_n(dparse *p, int n, const char *s) { return strcmp(ptn(p, n)->text, s) == 0; }
static int tok_ident(dparse *p) { return pt(p)->type == TK_IDENT; }
static void adv(dparse *p) { if (p->pos < p->lx.n - 1) p->pos++; }
static int accept(dparse *p, const char *s) {
  if (tok_is(p, s)) { adv(p); return 1; }
  return 0;
}
static void skip_balanced(dparse *p, const char *open, const char *close) {
  if (!accept(p, open)) return;
  int depth = 1;
  while (pt(p)->type != TK_EOF && depth > 0) {
    if (tok_is(p, open)) depth++;
    else if (tok_is(p, close)) depth--;
    adv(p);
  }
}
static void skip_angles(dparse *p) {
  if (!tok_is(p, "<")) return;
  int depth = 0;
  while (pt(p)->type != TK_EOF) {
    if (tok_is(p, "<")) depth++;
    else if (tok_is(p, ">")) { depth--; adv(p); if (depth <= 0) return; continue; }
    else if (tok_is(p, ">>")) { depth -= 2; adv(p); if (depth <= 0) return; continue; }
    adv(p);
  }
}
static void skip_annotations(dparse *p, dstrs *names) {
  while (tok_is(p, "@")) {
    if (tok_is_n(p, 1, "interface")) return;
    adv(p);
    char name[512]; size_t nn = 0;
    while (tok_ident(p)) {
      const char *t = pt(p)->text;
      if (nn && nn + 1 < sizeof name) name[nn++] = '.';
      size_t tl = strlen(t);
      if (nn + tl < sizeof name) { memcpy(name + nn, t, tl); nn += tl; }
      adv(p);
      if (tok_is(p, ".")) adv(p); else break;
    }
    name[nn] = 0;
    if (names && nn) ds_pushc(names, name);
    if (tok_is(p, "(")) skip_balanced(p, "(", ")");
  }
}
static void skip_modifiers(dparse *p, int *mods, dstrs *annos) {
  static const struct { const char *n; int bit; } modtab[] = {
      {"public", 0x0001}, {"private", 0x0002}, {"protected", 0x0004},
      {"static", 0x0008}, {"final", 0x0010}, {"synchronized", 0x0020},
      {"volatile", 0x0040}, {"transient", 0x0080}, {"native", 0x0100},
      {"abstract", 0x0400}, {"strictfp", 0x0800}, {"default", 0x10000}};
  for (;;) {
    if (tok_is(p, "@")) {
      if (tok_is_n(p, 1, "interface")) return;
      skip_annotations(p, annos);
      continue;
    }
    if (tok_is(p, "sealed") || tok_is(p, "non-sealed")) { adv(p); continue; }
    int matched = 0;
    for (size_t i = 0; i < sizeof(modtab) / sizeof(modtab[0]); i++) {
      if (strcmp(pt(p)->text, modtab[i].n) == 0) {
        if (mods) *mods |= modtab[i].bit;
        adv(p); matched = 1; break;
      }
    }
    if (!matched) break;
  }
}

static char *parse_qualified_name(dparse *p) {
  char buf[1024]; size_t n = 0;
  while (tok_ident(p)) {
    const char *t = pt(p)->text;
    size_t tl = strlen(t);
    if (n + tl + 2 >= sizeof buf) break;
    memcpy(buf + n, t, tl); n += tl;
    adv(p);
    if (tok_is(p, ".")) { buf[n++] = '.'; adv(p); }
    else break;
  }
  buf[n] = 0;
  return ddup(buf);
}

static char *parse_type_ref(dparse *p) {
  dstrs parts = {0};
  while (tok_ident(p)) {
    ds_pushc(&parts, pt(p)->text);
    adv(p);
    if (tok_is(p, "<")) skip_angles(p);
    if (tok_is(p, ".")) adv(p); else break;
  }
  while (tok_is(p, "[")) { adv(p); accept(p, "]"); }
  if (parts.n == 0) return ddup("java.lang.Object");
  size_t total = 1;
  for (int i = 0; i < parts.n; i++) total += strlen(parts.v[i]) + 1;
  char *out = (char *)GC_MALLOC(total);
  out[0] = 0;
  for (int i = 0; i < parts.n; i++) {
    if (i) strcat(out, ".");
    strcat(out, parts.v[i]);
  }
  return out;
}

static doc_elem *get_package(doc_ctx *ctx, dparse *p, const char *name) {
  const char *nm = name && *name ? name : "";
  for (int i = 0; i < ctx->npackages; i++)
    if (strcmp(ctx->packages[i]->qualified, nm) == 0) return ctx->packages[i];
  doc_elem *e = new_elem(ctx, 0 /* PACKAGE */, *nm ? nm : "", nm);
  e->is_package = 1;
  ctx_add_pkg(ctx, e);
  (void)p;
  return e;
}

static void parse_members(dparse *p, doc_elem *owner);

static void parse_type_decl(dparse *p, doc_elem *enclosing, const char *pkg) {
  int mods = 0;
  dstrs annos = {0};
  char *doc = p->pending_doc; int dstart = p->pending_start, dend = p->pending_end;
  p->pending_doc = NULL;
  skip_modifiers(p, &mods, &annos);
  int kind = 2;
  if (accept(p, "class")) kind = 2;
  else if (accept(p, "interface")) kind = 4;
  else if (accept(p, "enum")) kind = 1;
  else if (accept(p, "record")) { kind = 18; }
  else if (tok_is(p, "@") && tok_is_n(p, 1, "interface")) { adv(p); adv(p); kind = 3; }
  else return;
  if (kind == 1) mods |= 0x4000;
  if (kind == 4 || kind == 3) mods |= 0x0200;
  if (!tok_ident(p)) return;
  char *simple = ddup(pt(p)->text);
  adv(p);
  if (tok_is(p, "<")) skip_angles(p);
  if (tok_is(p, "(") && kind == 18) skip_balanced(p, "(", ")");
  char qbuf[1024];
  if (enclosing) snprintf(qbuf, sizeof qbuf, "%s.%s", enclosing->qualified, simple);
  else if (pkg && *pkg) snprintf(qbuf, sizeof qbuf, "%s.%s", pkg, simple);
  else snprintf(qbuf, sizeof qbuf, "%s", simple);
  doc_elem *e = new_elem(p->ctx, kind, simple, qbuf);
  e->mods = mods;
  e->is_type = 1;
  e->is_record = kind == 18;
  e->is_enum = kind == 1;
  e->start = dstart; e->end = dend;
  if (doc) e->doc = strip_doc_comment(doc);
  for (int i = 0; i < annos.n; i++) ds_pushc(&e->annotations, annos.v[i]);
  if (accept(p, "extends")) {
    e->super_name = parse_type_ref(p);
    while (accept(p, ",")) { char *t = parse_type_ref(p); ds_pushc(&e->interfaces, t); }
  }
  if (accept(p, "implements")) {
    do {
      char *t = parse_type_ref(p);
      if (enclosing == NULL || kind != 4) ds_pushc(&e->interfaces, t);
      else break;
    } while (accept(p, ","));
  }
  if (accept(p, "permits")) {
    do { parse_type_ref(p); } while (accept(p, ","));
  }
  if (accept(p, "{")) {
    if (enclosing) elem_add_child(enclosing, e);
    ctx_add_type(p->ctx, e);
    if (!enclosing) ctx_add_root(p->ctx, e);
    doc_elem *pkgElem = get_package(p->ctx, p, pkg);
    if (!enclosing) elem_add_child(pkgElem, e);
    parse_members(p, e);
    accept(p, "}");
    if (kind == 2 || kind == 18 || kind == 1) {
      int has_ctor = 0;
      for (int i = 0; i < e->nchildren; i++) if (e->children[i]->kind == 11) has_ctor = 1;
      if (!has_ctor) {
        doc_elem *c = new_ns_elem(p->ctx, 11, e->simple);
        c->type_name = ddup(e->qualified);
        c->mods = (kind == 1 ? 0x0002 : 0x0001);
        c->is_member = 1;
        ctx_add_elem(p->ctx, c);
        elem_add_child(e, c);
      }
    }
  }
  if (e->doc) parse_doc_tree(e);
}

static void parse_param_list(dparse *p, doc_elem *m) {
  if (!accept(p, "(")) return;
  while (pt(p)->type != TK_EOF && !tok_is(p, ")")) {
    int mods = 0; dstrs annos = {0};
    skip_modifiers(p, &mods, &annos);
    char *t = parse_type_ref(p);
    accept(p, "...");
    if (!tok_ident(p)) {
      if (tok_is(p, ",")) { adv(p); continue; }
      if (!tok_is(p, ")")) adv(p);
      continue;
    }
    char *nm = ddup(pt(p)->text); adv(p);
    while (tok_is(p, "[")) { adv(p); accept(p, "]"); }
    doc_elem *pe = new_ns_elem(p->ctx, 7 /* PARAMETER */, nm);
    pe->type_name = t;
    pe->mods = mods;
    pe->is_member = 1;
    ctx_add_elem(p->ctx, pe);
    elem_add_child(m, pe);
    doc_elem **nv = (doc_elem **)GC_MALLOC(sizeof(doc_elem *) * (size_t)(m->nparams + 1));
    if (m->nparams) memcpy(nv, m->params, sizeof(doc_elem *) * (size_t)m->nparams);
    nv[m->nparams++] = pe;
    m->params = nv;
    if (!accept(p, ",")) break;
  }
  accept(p, ")");
}

static void parse_members(dparse *p, doc_elem *owner) {
  while (pt(p)->type != TK_EOF && !tok_is(p, "}")) {
    if (pt(p)->type == TK_DOC) {
      p->pending_doc = pt(p)->text;
      p->pending_start = pt(p)->start;
      p->pending_end = pt(p)->end;
      adv(p);
      continue;
    }
    if (accept(p, ";")) continue;
    int mods = 0;
    dstrs annos = {0};
    char *doc = p->pending_doc; int dstart = p->pending_start, dend = p->pending_end;
    p->pending_doc = NULL;
    skip_modifiers(p, &mods, &annos);
    if (tok_is(p, "class") || tok_is(p, "interface") || tok_is(p, "enum") ||
        (tok_is(p, "record") && tok_ident(p) && tok_is_n(p, 1, "")) ||
        tok_is(p, "record") || (tok_is(p, "@") && tok_is_n(p, 1, "interface"))) {
      p->pending_doc = doc; p->pending_start = dstart; p->pending_end = dend;
      /* restore annotations by parsing anew; they are rare on nested types */
      parse_type_decl(p, owner, NULL);
      continue;
    }
    if (accept(p, "{")) { p->pos--; skip_balanced(p, "{", "}"); continue; }
    /* enum constants: IDENT followed by , ; ( ) { before any type/member */
    if (owner->is_enum && tok_ident(p) && !tok_is(p, "extends") && !tok_is(p, "implements") &&
        (tok_is_n(p, 1, ",") || tok_is_n(p, 1, ";") || tok_is_n(p, 1, "(") || tok_is_n(p, 1, "{") ||
         tok_is_n(p, 1, "}"))) {
      char *nm = ddup(pt(p)->text);
      doc_elem *c = new_ns_elem(p->ctx, 5 /* ENUM_CONSTANT */, nm);
      c->mods = 0x0001 | 0x0008 | 0x0010;
      c->type_name = ddup(owner->qualified);
      c->is_member = 1;
      if (doc) c->doc = strip_doc_comment(doc);
      ctx_add_elem(p->ctx, c);
      elem_add_child(owner, c);
      adv(p);
      if (tok_is(p, "(")) skip_balanced(p, "(", ")");
      if (tok_is(p, "{")) skip_balanced(p, "{", "}");
      if (tok_is(p, ",")) { adv(p); continue; }
      accept(p, ";");
      continue;
    }
    /* constructor or method: detect name(Type)... after optional type */
    int saved = p->pos;
    char *type = NULL;
    if (!tok_is(p, owner->simple)) {
      type = parse_type_ref(p);
    }
    if (!tok_ident(p)) {
      /* consume unknown tokens to avoid loops */
      if (tok_is(p, "}")) break;
      adv(p);
      continue;
    }
    char *name = ddup(pt(p)->text);
    adv(p);
    if (tok_is(p, "(")) {
      int kind = (type == NULL || strcmp(name, owner->simple) == 0) ? 11 /* CONSTRUCTOR */ : 10 /* METHOD */;
      doc_elem *m = new_ns_elem(p->ctx, kind, name);
      m->mods = mods;
      m->type_name = type ? type : ddup(owner->qualified);
      m->is_member = 1;
      m->start = dstart; m->end = dend;
      if (doc) m->doc = strip_doc_comment(doc);
      for (int i = 0; i < annos.n; i++) ds_pushc(&m->annotations, annos.v[i]);
      ctx_add_elem(p->ctx, m);
      elem_add_child(owner, m);
      parse_param_list(p, m);
      while (tok_is(p, "[")) { adv(p); accept(p, "]"); }
      if (accept(p, "throws")) {
        do { char *t = parse_type_ref(p); ds_pushc(&m->thrown, t); } while (accept(p, ","));
      }
      if (tok_is(p, "{")) skip_balanced(p, "{", "}");
      else accept(p, ";");
      if (m->doc) parse_doc_tree(m);
      continue;
    }
    /* field declaration */
    do {
      if (!tok_is(p, ",") && !tok_is(p, ";")) {
        /* name already consumed first iteration */
      }
      doc_elem *f = new_ns_elem(p->ctx, 6 /* FIELD */, name);
      f->mods = mods;
      f->type_name = type ? ddup(type) : ddup("java.lang.Object");
      f->is_member = 1;
      if (doc) f->doc = strip_doc_comment(doc);
      for (int i = 0; i < annos.n; i++) ds_pushc(&f->annotations, annos.v[i]);
      ctx_add_elem(p->ctx, f);
      elem_add_child(owner, f);
      while (tok_is(p, "[")) { adv(p); accept(p, "]"); }
      if (accept(p, "=")) {
        int depth = 0;
        while (pt(p)->type != TK_EOF) {
          if (tok_is(p, "(") || tok_is(p, "{") || tok_is(p, "[")) depth++;
          else if (tok_is(p, ")") || tok_is(p, "}") || tok_is(p, "]")) { if (depth == 0) break; depth--; }
          if (depth == 0 && (tok_is(p, ",") || tok_is(p, ";"))) break;
          adv(p);
        }
      }
      if (f->doc) parse_doc_tree(f);
      if (accept(p, ",")) {
        if (tok_ident(p)) { name = ddup(pt(p)->text); adv(p); continue; }
      }
      break;
    } while (1);
    accept(p, ";");
    (void)saved;
  }
}

static doc_ctx *doc_parse_source(doc_ctx *ctx, const char *path, int64_t file_obj, const char *src, size_t len) {
  if (!ctx) ctx = (doc_ctx *)GC_MALLOC(sizeof(doc_ctx));
  if (!ctx->source_version) ctx->source_version = 21;
  int start_types = ctx->ntypes;
  dparse p;
  memset(&p, 0, sizeof p);
  p.ctx = ctx;
  p.src = src;
  p.srclen = len;
  doc_lex(src, len, &p.lx);
  char *pkg = ddup("");
  while (pt(&p)->type != TK_EOF) {
    if (pt(&p)->type == TK_DOC) {
      p.pending_doc = pt(&p)->text;
      p.pending_start = pt(&p)->start;
      p.pending_end = pt(&p)->end;
      adv(&p);
      continue;
    }
    if (accept(&p, ";")) continue;
    if (accept(&p, "package")) {
      pkg = parse_qualified_name(&p);
      accept(&p, ";");
      get_package(ctx, &p, pkg);
      continue;
    }
    if (accept(&p, "import")) {
      while (pt(&p)->type != TK_EOF && !tok_is(&p, ";")) adv(&p);
      accept(&p, ";");
      continue;
    }
    if (tok_is(&p, "class") || tok_is(&p, "interface") || tok_is(&p, "enum") ||
        tok_is(&p, "record") || tok_is(&p, "@") || pt(&p)->type == TK_IDENT || tok_is(&p, "public") ||
        tok_is(&p, "final") || tok_is(&p, "abstract") || tok_is(&p, "strictfp") || tok_is(&p, "sealed")) {
      int before = p.pos;
      parse_type_decl(&p, NULL, pkg);
      if (p.pos == before) adv(&p);
      continue;
    }
    if (tok_is(&p, "module")) {
      while (pt(&p)->type != TK_EOF) adv(&p);
      break;
    }
    adv(&p);
  }
  /* record file for Elements.getFileObjectOf */
  doc_file *nf = (doc_file *)GC_MALLOC(sizeof(doc_file) * (size_t)(ctx->nfiles + 1));
  if (ctx->nfiles) memcpy(nf, ctx->files, sizeof(doc_file) * (size_t)ctx->nfiles);
  ctx->files = nf;
  doc_file *f = &ctx->files[ctx->nfiles++];
  f->path = ddup(path ? path : "");
  f->file_obj = file_obj;
  f->content = ddup(src ? src : "");
  f->types = NULL; f->ntypes = 0;
  for (int i = start_types; i < ctx->ntypes; i++) {
    doc_elem *e = ctx->types[i];
    if (e->file_obj == 0) e->file_obj = file_obj;
  }
  return ctx;
}

/* ------------------------------------------------------- Java model objects */
static int64_t doc_name_obj(const char *s) {
  int64_t o = new_obj("jc/NameImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = dstr(s ? s : "");
  return o;
}

static int doc_type_kind_for(const char *name) {
  if (!name) return 12;
  if (strcmp(name, "boolean") == 0) return 0;
  if (strcmp(name, "byte") == 0) return 1;
  if (strcmp(name, "short") == 0) return 2;
  if (strcmp(name, "int") == 0) return 3;
  if (strcmp(name, "long") == 0) return 4;
  if (strcmp(name, "char") == 0) return 5;
  if (strcmp(name, "float") == 0) return 6;
  if (strcmp(name, "double") == 0) return 7;
  if (strcmp(name, "void") == 0) return 8;
  if (strchr(name, '[')) return 11;
  return 12;
}

static int64_t doc_type_obj_kind(const char *name, int kind) {
  int64_t o = new_obj("jc/TypeMirrorImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = dstr(name && *name ? name : "java.lang.Object");
  *(int32_t *)((char *)(intptr_t)o + 16) = kind;
  return o;
}
static int64_t doc_type_obj(const char *name) {
  return doc_type_obj_kind(name, doc_type_kind_for(name));
}

static doc_elem *doc_elem_of(int64_t obj) {
  if (!obj) return NULL;
  jc_class *k = jc_class_of(obj);
  if (!k || strcmp(k->name, "jc/ElementImpl") != 0) return NULL;
  doc_elem *e = *(doc_elem **)((char *)(intptr_t)obj + 32);
  if (!e || e->magic != 0x4a43444f) return NULL;
  return e;
}

static int64_t doc_elem_obj(doc_elem *e) {
  if (!e) return 0;
  if (e->jobj) return e->jobj;
  int64_t o = new_obj("jc/ElementImpl");
  *(int64_t *)((char *)(intptr_t)o + 8) = dstr(e->simple ? e->simple : "");
  *(int64_t *)((char *)(intptr_t)o + 16) = dstr(e->qualified ? e->qualified : "");
  *(int32_t *)((char *)(intptr_t)o + 24) = e->kind;
  *(void **)((char *)(intptr_t)o + 32) = e;
  e->jobj = o;
  return o;
}

static int64_t doc_elem_list(doc_elem **v, int n) {
  int64_t l = new_list();
  for (int i = 0; i < n; i++) list_add(l, doc_elem_obj(v[i]));
  return l;
}

static int64_t doc_modifiers_obj(doc_elem *e) {
  int64_t s = new_set();
  static const struct { int bit; int idx; } tab[] = {
      {0x0001, 0}, {0x0004, 1}, {0x0002, 2}, {0x0400, 3}, {0x0008, 4},
      {0x0010, 5}, {0x0080, 6}, {0x0040, 7}, {0x0020, 8}, {0x0100, 9},
      {0x0800, 10}, {0x10000, 11}};
  for (size_t i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
    if (e && (e->mods & tab[i].bit)) jc_set_add(s, jc_tool_modifier_const(tab[i].idx));
  return s;
}

int64_t jc_doc_elem_asType(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return doc_type_obj("java.lang.Object");
  if (e->kind == 6 || e->kind == 7 || e->kind == 5 || e->kind == 10)
    return doc_type_obj(e->type_name);
  if (e->kind == 2 || e->kind == 3 || e->kind == 4 || e->kind == 1 || e->kind == 18)
    return doc_type_obj_kind(e->qualified, 12);
  return doc_type_obj(e->type_name);
}
int64_t jc_doc_elem_getKind(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return jc_model_elemkind_const(2);
  return jc_model_elemkind_const(e->kind);
}
int64_t jc_doc_elem_getModifiers(int64_t o) {
  return doc_modifiers_obj(doc_elem_of(o));
}
int64_t jc_doc_elem_simpleName(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) {
    if (o) {
      int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
      if (s) return doc_name_obj(dutf8(s));
    }
    return doc_name_obj("");
  }
  return doc_name_obj(e->simple);
}
int64_t jc_doc_elem_qualifiedName(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) {
    if (o) {
      int64_t s = *(int64_t *)((char *)(intptr_t)o + 16);
      if (s) return doc_name_obj(dutf8(s));
    }
    return doc_name_obj("");
  }
  return doc_name_obj(e->qualified);
}
int64_t jc_doc_elem_enclosing(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  return e && e->enclosing ? doc_elem_obj(e->enclosing) : 0;
}
int64_t jc_doc_elem_enclosed(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return new_list();
  return doc_elem_list(e->children, e->nchildren);
}
int64_t jc_doc_elem_annomirrors(int64_t o) { (void)o; return new_list(); }
int64_t jc_doc_elem_toString(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) {
    if (o && jc_class_of(o) && strcmp(jc_class_of(o)->name, "jc/ElementImpl") == 0) {
      int64_t q = *(int64_t *)((char *)(intptr_t)o + 16);
      if (q) return q;
    }
    return dstr("");
  }
  return dstr(e->qualified && *e->qualified ? e->qualified : e->simple);
}
int32_t jc_doc_elem_equals(int64_t a, int64_t b) {
  doc_elem *ea = doc_elem_of(a), *eb = doc_elem_of(b);
  if (ea && eb) return ea == eb;
  return a == b;
}
int32_t jc_doc_elem_hashCode(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return 0;
  const char *s = e->qualified ? e->qualified : "";
  int h = 0;
  for (; *s; s++) h = h * 31 + (unsigned char)*s;
  return h;
}
int64_t jc_doc_elem_nesting(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  int idx = (e && e->enclosing) ? 1 : 0;
  return jc_tool_nesting_const(idx);
}
int64_t jc_doc_elem_superclass(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return doc_type_obj("java.lang.Object");
  if (e->kind == 4) return 0;
  return doc_type_obj(e->super_name && *e->super_name ? e->super_name : "java.lang.Object");
}
int64_t jc_doc_elem_interfaces(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  int64_t l = new_list();
  if (e) for (int i = 0; i < e->interfaces.n; i++) list_add(l, doc_type_obj(e->interfaces.v[i]));
  return l;
}
int64_t jc_doc_elem_emptyList(int64_t o) { (void)o; return new_list(); }
int32_t jc_doc_elem_zero(int64_t o) { (void)o; return 0; }
int32_t jc_doc_elem_zero2(int64_t o, int64_t a) { (void)o; (void)a; return 0; }
int64_t jc_doc_elem_returnType(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return doc_type_obj("void");
  return doc_type_obj(e->kind == 11 ? "void" : e->type_name);
}
int64_t jc_doc_elem_parameters(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  if (!e) return new_list();
  return doc_elem_list(e->params, e->nparams);
}
int64_t jc_doc_elem_thrownTypes(int64_t o) {
  doc_elem *e = doc_elem_of(o);
  int64_t l = new_list();
  if (e) for (int i = 0; i < e->thrown.n; i++) list_add(l, doc_type_obj(e->thrown.v[i]));
  return l;
}

/* Elements implementation */
static doc_ctx *doc_ctx_of_self(int64_t self) {
  if (!self) return NULL;
  return *(doc_ctx **)((char *)(intptr_t)self + 8);
}
static doc_elem *ctx_find_type(doc_ctx *ctx, const char *name) {
  if (!ctx || !name) return NULL;
  for (int i = 0; i < ctx->ntypes; i++) {
    doc_elem *e = ctx->types[i];
    if (strcmp(e->qualified, name) == 0 || strcmp(e->simple, name) == 0) return e;
  }
  /* nested names use $ in binary name */
  for (int i = 0; i < ctx->ntypes; i++) {
    doc_elem *e = ctx->types[i];
    size_t n = strlen(name);
    char *alt = (char *)GC_MALLOC(n + 1); size_t k = 0;
    for (size_t j = 0; j < n; j++) alt[k++] = name[j] == '$' ? '.' : name[j];
    alt[k] = 0;
    if (strcmp(e->qualified, alt) == 0) return e;
  }
  return NULL;
}
static doc_elem *ctx_find_package(doc_ctx *ctx, const char *name) {
  if (!ctx) return NULL;
  const char *nm = name ? name : "";
  for (int i = 0; i < ctx->npackages; i++)
    if (strcmp(ctx->packages[i]->qualified, nm) == 0) return ctx->packages[i];
  return NULL;
}
static doc_elem *ctx_package_of(doc_ctx *ctx, doc_elem *e) {
  if (!ctx || !e) return NULL;
  while (e && e->enclosing) e = e->enclosing;
  const char *q = e ? e->qualified : "";
  const char *dot = strrchr(q, '.');
  char pkg[512];
  if (dot) {
    size_t n = (size_t)(dot - q);
    if (n >= sizeof pkg) n = sizeof pkg - 1;
    memcpy(pkg, q, n); pkg[n] = 0;
  } else pkg[0] = 0;
  doc_elem *p = ctx_find_package(ctx, pkg);
  if (!p && ctx) { p = get_package(ctx, NULL, pkg); }
  return p;
}
int64_t jc_doc_getTypeElement(int64_t self, int64_t name) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  char *s = dutf8(name);
  doc_elem *e = ctx_find_type(ctx, s);
  return e ? doc_elem_obj(e) : 0;
}
int64_t jc_doc_getPackageElement(int64_t self, int64_t name) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  char *s = dutf8(name);
  doc_elem *e = ctx_find_package(ctx, s);
  if (!e && ctx) e = get_package(ctx, NULL, s ? s : "");
  return e ? doc_elem_obj(e) : 0;
}
int64_t jc_doc_getPackageOf(int64_t self, int64_t elem) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  doc_elem *e = doc_elem_of(elem);
  doc_elem *p = ctx_package_of(ctx, e);
  return p ? doc_elem_obj(p) : 0;
}
int64_t jc_doc_getBinaryName(int64_t self, int64_t elem) {
  (void)self;
  doc_elem *e = doc_elem_of(elem);
  if (!e) return doc_name_obj("");
  char *q = ddup(e->qualified);
  for (char *p = q; *p; p++) if (*p == '.') {
    /* only nested separators should become $; approximate by checking after type start */
  }
  return doc_name_obj(e->qualified);
}
int64_t jc_doc_getAllMembers(int64_t self, int64_t elem) {
  (void)self;
  doc_elem *e = doc_elem_of(elem);
  if (!e) return new_list();
  return doc_elem_list(e->children, e->nchildren);
}
int64_t jc_doc_getDocComment(int64_t self, int64_t elem) {
  (void)self;
  doc_elem *e = doc_elem_of(elem);
  if (!e || !e->doc) return 0;
  return dstr(e->doc);
}
int32_t jc_doc_isDeprecated(int64_t self, int64_t elem) {
  (void)self;
  doc_elem *e = doc_elem_of(elem);
  return e && e->doc && strstr(e->doc, "@deprecated") != NULL;
}
int64_t jc_doc_getName(int64_t self, int64_t cs) {
  (void)self;
  char *s = dutf8(cs);
  return doc_name_obj(s ? s : "");
}
int64_t jc_doc_getOutermost(int64_t self, int64_t elem) {
  (void)self;
  doc_elem *e = doc_elem_of(elem);
  while (e && e->enclosing) e = e->enclosing;
  return e ? doc_elem_obj(e) : 0;
}
int64_t jc_doc_getFileObjectOf(int64_t self, int64_t elem) {
  (void)self;
  doc_elem *e = doc_elem_of(elem);
  return e ? e->file_obj : 0;
}

/* Types implementation */
int64_t jc_doc_types_asElement(int64_t self, int64_t type) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  if (!type) return 0;
  char *s = dutf8(*(int64_t *)((char *)(intptr_t)type + 8));
  doc_elem *e = ctx_find_type(ctx, s);
  return e ? doc_elem_obj(e) : 0;
}
int32_t jc_doc_types_same(int64_t self, int64_t a, int64_t b) {
  (void)self;
  if (a == b) return 1;
  if (!a || !b) return 0;
  int64_t sa = *(int64_t *)((char *)(intptr_t)a + 8);
  int64_t sb = *(int64_t *)((char *)(intptr_t)b + 8);
  if (!sa || !sb) return 0;
  return jc_str_equals(sa, sb) != 0;
}
int64_t jc_doc_types_identity(int64_t self, int64_t t) { (void)self; return t; }
int64_t jc_doc_types_emptyList(int64_t self, int64_t t) { (void)self; (void)t; return new_list(); }

/* ------------------------------------------------------------ doc tree APIs */
static doc_node *doc_node_of(int64_t obj) {
  if (!obj) return NULL;
  jc_class *k = jc_class_of(obj);
  if (!k) return NULL;
  if (strcmp(k->name, "jc/DocTreeImpl") != 0 && strcmp(k->name, "jc/DocCommentTreeImpl") != 0)
    return NULL;
  return *(doc_node **)((char *)(intptr_t)obj + 8);
}
int64_t jc_doc_tree_toString(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n) return dstr("");
  if (n->text && *n->text) return dstr(n->text);
  if (n->nchildren > 0 && n->children[0] && n->children[0]->text) return dstr(n->children[0]->text);
  return dstr("");
}
static int64_t doc_node_obj(doc_node *n) {
  if (!n) return 0;
  if (n->jobj) return n->jobj;
  const char *cls = n->kind == 5 ? "jc/DocCommentTreeImpl" : "jc/DocTreeImpl";
  int64_t o = new_obj(cls);
  *(void **)((char *)(intptr_t)o + 8) = n;
  n->jobj = o;
  return o;
}
static int64_t doc_node_list(doc_node **v, int n) {
  int64_t l = new_list();
  for (int i = 0; i < n; i++) list_add(l, doc_node_obj(v[i]));
  return l;
}
int64_t jc_doc_tree_kind(int64_t o) {
  doc_node *n = doc_node_of(o);
  return jc_doc_treekind_const(n ? n->kind : 41);
}
int64_t jc_doc_tree_body(int64_t o) {
  doc_node *n = doc_node_of(o);
  return dstr(n && n->text ? n->text : "");
}
int64_t jc_doc_tree_tag(int64_t o) {
  doc_node *n = doc_node_of(o);
  return dstr(n && n->text2 ? n->text2 : "");
}
int64_t jc_doc_tree_children(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n) return new_list();
  return doc_node_list(n->children, n->nchildren);
}
int64_t jc_doc_tree_child0(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n || n->nchildren == 0) return 0;
  return doc_node_obj(n->children[0]);
}
int64_t jc_doc_tree_ident_name(int64_t o) {
  doc_node *n = doc_node_of(o);
  return doc_name_obj(n && n->text ? n->text : "");
}
int64_t jc_doc_tree_name(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n) return 0;
  if (n->kind == 1 /* AUTHOR */ || n->kind == 24 /* SEE */) return doc_node_list(n->children, n->nchildren);
  if (n->kind == 20 /* PARAM */) {
    doc_node *id = new_dnode(14 /* IDENTIFIER */, n->text, n->start, n->end);
    id->owner = n->owner;
    return doc_node_obj(id);
  }
  return doc_name_obj(n->text ? n->text : "");
}
int64_t jc_doc_tree_reference(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n) return 0;
  if (n->kind == 24 /* SEE */) {
    doc_node *r = new_dnode(22 /* REFERENCE */, n->text, n->start, n->end);
    r->owner = n->owner;
    int64_t l = new_list();
    list_add(l, doc_node_obj(r));
    return l;
  }
  doc_node *r = new_dnode(22 /* REFERENCE */, n->text, n->start, n->end);
  r->owner = n->owner;
  return doc_node_obj(r);
}
int64_t jc_doc_tree_attrkind(int64_t o) { (void)o; return jc_doc_attrkind_const(1); }
int64_t jc_doc_comment_first(int64_t o) {
  doc_node *n = doc_node_of(o);
  int64_t l = new_list();
  if (n && n->first) list_add(l, doc_node_obj(n->first));
  return l;
}
int64_t jc_doc_comment_body(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n) return new_list();
  return doc_node_list(n->children, n->nchildren);
}
int64_t jc_doc_comment_tags(int64_t o) {
  doc_node *n = doc_node_of(o);
  if (!n) return new_list();
  return doc_node_list(n->tags, n->ntags);
}
int64_t jc_doc_comment_emptyList(int64_t o) { (void)o; return new_list(); }

/* DocTreeVisitor dispatch. */
typedef struct pure_kind_map { int kind; const char *method; const char *type; } pure_kind_map;
static const pure_kind_map doc_visit_map[] = {
    {5, "visitDocComment", "DocCommentTree"}, {34, "visitText", "TextTree"},
    {1, "visitAuthor", "AuthorTree"}, {20, "visitParam", "ParamTree"},
    {23, "visitReturn", "ReturnTree"}, {35, "visitThrows", "ThrowsTree"},
    {12, "visitThrows", "ThrowsTree"}, {24, "visitSee", "SeeTree"},
    {17, "visitLink", "LinkTree"}, {18, "visitLink", "LinkTree"},
    {19, "visitLiteral", "LiteralTree"}, {2, "visitLiteral", "LiteralTree"},
    {14, "visitIdentifier", "IdentifierTree"}, {22, "visitReference", "ReferenceTree"},
    {36, "visitUnknownBlockTag", "UnknownBlockTagTree"},
    {37, "visitUnknownInlineTag", "UnknownInlineTagTree"},
    {28, "visitSince", "SinceTree"}, {40, "visitVersion", "VersionTree"},
    {4, "visitDeprecated", "DeprecatedTree"}, {6, "visitDocRoot", "DocRootTree"},
    {7, "visitDocType", "DocTypeTree"}, {3, "visitComment", "CommentTree"},
    {9, "visitEntity", "EntityTree"}, {16, "visitInheritDoc", "InheritDocTree"},
    {39, "visitValue", "ValueTree"}, {10, "visitErroneous", "ErroneousTree"},
    {31, "visitStartElement", "StartElementTree"}, {8, "visitEndElement", "EndElementTree"},
    {0, "visitAttribute", "AttributeTree"},
};

int64_t jc_doc_scanner_scan(int64_t self, int64_t tree, int64_t p);

static int64_t doc_default_scan(int64_t visitor, doc_node *n, int64_t p) {
  int64_t last = 0;
  if (!n) return 0;
  for (int i = 0; i < n->nchildren; i++) {
    int64_t v = jc_doc_scanner_scan(visitor, doc_node_obj(n->children[i]), p);
    if (v) last = v;
  }
  for (int i = 0; i < n->ntags; i++) {
    int64_t v = jc_doc_scanner_scan(visitor, doc_node_obj(n->tags[i]), p);
    if (v) last = v;
  }
  return last;
}

int64_t jc_doc_tree_accept(int64_t o, int64_t visitor, int64_t p) {
  doc_node *n = doc_node_of(o);
  if (!n || !visitor) return 0;
  for (size_t i = 0; i < sizeof(doc_visit_map) / sizeof(doc_visit_map[0]); i++) {
    if (doc_visit_map[i].kind != n->kind) continue;
    char desc[256];
    snprintf(desc, sizeof desc, "(Lcom/sun/source/doctree/%s;Ljava/lang/Object;)Ljava/lang/Object;",
             doc_visit_map[i].type);
    void *fn = method_fn(visitor, doc_visit_map[i].method, desc);
    if (fn) return ((int64_t (*)(int64_t, int64_t, int64_t))fn)(visitor, o, p);
    return doc_default_scan(visitor, n, p);
  }
  void *fn = method_fn(visitor, "visitOther", "(Lcom/sun/source/doctree/DocTree;Ljava/lang/Object;)Ljava/lang/Object;");
  if (fn) return ((int64_t (*)(int64_t, int64_t, int64_t))fn)(visitor, o, p);
  return doc_default_scan(visitor, n, p);
}
int64_t jc_doc_scanner_scan(int64_t self, int64_t tree, int64_t p) {
  if (!self || !tree) return 0;
  return jc_doc_tree_accept(tree, self, p);
}
int64_t jc_doc_scanner_scan_iter(int64_t self, int64_t iterable, int64_t p) {
  dptrs objs = {0};
  read_objects(iterable, &objs);
  int64_t last = 0;
  for (int i = 0; i < objs.n; i++) {
    int64_t v = jc_doc_scanner_scan(self, (int64_t)(intptr_t)objs.v[i], p);
    if (v) last = v;
  }
  return last;
}
int64_t jc_doc_scanner_reduce(int64_t self, int64_t a, int64_t b) {
  (void)self;
  return a ? a : b;
}
#define SCAN_VISIT(NAME, TYPE) \
int64_t jc_doc_scanner_##NAME(int64_t self, int64_t tree, int64_t p) { \
  (void)self; (void)tree; (void)p; return 0; }
SCAN_VISIT(visitText, TextTree)
SCAN_VISIT(visitDocComment, DocCommentTree)
SCAN_VISIT(visitOther, DocTree)
SCAN_VISIT(visitBlockTag, BlockTagTree)
int64_t jc_doc_pathscanner_scan(int64_t self, int64_t path, int64_t p) {
  if (!self || !path) return 0;
  *(int64_t *)((char *)(intptr_t)self + 8) = path;
  int64_t leaf = *(int64_t *)((char *)(intptr_t)path + 24);
  return jc_doc_scanner_scan(self, leaf, p);
}
int64_t jc_doc_pathscanner_current(int64_t self) {
  return self ? *(int64_t *)((char *)(intptr_t)self + 8) : 0;
}

/* DocTrees */
static doc_ctx *doc_ctx_from_trees(int64_t self) { return doc_ctx_of_self(self); }
int64_t jc_doc_trees_instance(int64_t task_or_env) {
  doc_ctx *ctx = (doc_ctx *)(intptr_t)task_or_env;
  if (task_or_env) {
    jc_class *k = jc_class_of(task_or_env);
    if (k) {
      if (strcmp(k->name, "com/sun/tools/javac/api/JavacTaskImpl") == 0 ||
          strcmp(k->name, "jdk/javadoc/internal/api/JavadocTaskImpl") == 0) {
        task_state *ts = *(task_state **)((char *)(intptr_t)task_or_env + 8);
        if (ts && ts->file_manager) ctx = NULL;
        /* doc task stores its state in a different layout; resolved below if needed */
      }
    }
    /* ProcessingEnvironment/our impls hold doc_ctx at offset 8 */
    doc_ctx *c2 = *(doc_ctx **)((char *)(intptr_t)task_or_env + 8);
    if (c2 && ((doc_elem *)c2)->magic == 0) { }
  }
  int64_t t = new_obj("com/sun/source/util/DocTrees");
  *(void **)((char *)(intptr_t)t + 8) = ctx;
  return t;
}
int64_t jc_doc_trees_get_element(int64_t self, int64_t elem) {
  doc_ctx *ctx = doc_ctx_from_trees(self);
  (void)ctx;
  doc_elem *e = doc_elem_of(elem);
  if (!e) return 0;
  if (!e->tree && e->doc) parse_doc_tree(e);
  return e->tree ? doc_node_obj(e->tree) : 0;
}
int64_t jc_doc_trees_get_treepath(int64_t self, int64_t path) { (void)self; (void)path; return 0; }
int64_t jc_doc_trees_get_file(int64_t self, int64_t fo) {
  doc_ctx *ctx = doc_ctx_from_trees(self);
  if (!ctx || !fo) return 0;
  char *path = dutf8(jc_tool_fo_getName(fo));
  for (int i = 0; i < ctx->nfiles; i++) {
    if (ctx->files[i].file_obj == fo || (path && strcmp(ctx->files[i].path, path) == 0)) {
      for (int j = 0; j < ctx->nelems; j++) {
        doc_elem *e = ctx->elems[j];
        if (e->file_obj == fo && e->doc) {
          parse_doc_tree(e);
          return doc_node_obj(e->tree);
        }
      }
    }
  }
  return 0;
}
int64_t jc_doc_trees_get_path(int64_t self, int64_t fo, int64_t pkg) { (void)self; (void)fo; (void)pkg; return 0; }
int64_t jc_doc_trees_getElement(int64_t self, int64_t path) {
  (void)self;
  if (!path) return 0;
  int64_t leaf = *(int64_t *)((char *)(intptr_t)path + 24);
  doc_node *n = doc_node_of(leaf);
  if (n && n->owner) return doc_elem_obj(n->owner);
  return 0;
}
int64_t jc_doc_trees_getType(int64_t self, int64_t path) {
  int64_t e = jc_doc_trees_getElement(self, path);
  return jc_doc_elem_asType(e);
}
int64_t jc_doc_trees_firstSentence(int64_t self, int64_t list) {
  (void)self;
  dptrs objs = {0};
  read_objects(list, &objs);
  int64_t out = new_list();
  for (int i = 0; i < objs.n; i++) {
    int64_t tree = (int64_t)(intptr_t)objs.v[i];
    doc_node *n = doc_node_of(tree);
    if (n && n->kind == 5 && n->first) list_add(out, doc_node_obj(n->first));
    else list_add(out, tree);
  }
  return out;
}
int64_t jc_doc_trees_break(int64_t self) { (void)self; return 0; }
int64_t jc_doc_trees_positions(int64_t self) {
  int64_t p = new_obj("jc/DocTreeImpl");
  *(void **)((char *)(intptr_t)p + 8) = NULL;
  (void)self;
  return p;
}
int64_t jc_doc_trees_chars(int64_t self, int64_t entity) {
  (void)self; (void)entity;
  return dstr("");
}
void jc_doc_trees_print(int64_t self, int64_t kind, int64_t msg, int64_t tree, int64_t comment, int64_t cu) {
  (void)self; (void)tree; (void)comment; (void)cu;
  char *s = dutf8(msg);
  if (s) fprintf(stderr, "%s\n", s);
  (void)kind;
}

/* TreePath / DocTreePath */
void jc_doc_treepath_init(int64_t o, int64_t unit) {
  *(int64_t *)((char *)(intptr_t)o + 8) = unit;
}
void jc_doc_treepath_init2(int64_t o, int64_t parent, int64_t leaf) {
  *(int64_t *)((char *)(intptr_t)o + 8) = parent;
  *(int64_t *)((char *)(intptr_t)o + 16) = leaf;
}
int64_t jc_doc_treepath_getPath(int64_t unit, int64_t leaf) {
  int64_t o = new_obj("com/sun/source/util/TreePath");
  *(int64_t *)((char *)(intptr_t)o + 8) = unit;
  *(int64_t *)((char *)(intptr_t)o + 16) = leaf;
  return o;
}
int64_t jc_doc_treepath_getPath2(int64_t parent, int64_t leaf) {
  int64_t o = new_obj("com/sun/source/util/TreePath");
  *(int64_t *)((char *)(intptr_t)o + 8) = parent;
  *(int64_t *)((char *)(intptr_t)o + 16) = leaf;
  return o;
}
int64_t jc_doc_treepath_unit(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0; }
int64_t jc_doc_treepath_leaf(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 16) : 0; }
int64_t jc_doc_treepath_parent(int64_t o) { (void)o; return 0; }
int64_t jc_doc_treepath_iterator(int64_t o) { (void)o; return new_list(); }

void jc_doc_dtpath_init(int64_t o, int64_t tp, int64_t dc) {
  *(int64_t *)((char *)(intptr_t)o + 8) = tp;
  *(int64_t *)((char *)(intptr_t)o + 16) = dc;
}
void jc_doc_dtpath_init2(int64_t o, int64_t parent, int64_t leaf) {
  *(int64_t *)((char *)(intptr_t)o + 8) = parent ? *(int64_t *)((char *)(intptr_t)parent + 8) : 0;
  *(int64_t *)((char *)(intptr_t)o + 16) = parent ? *(int64_t *)((char *)(intptr_t)parent + 16) : 0;
  *(int64_t *)((char *)(intptr_t)o + 24) = leaf;
  *(int64_t *)((char *)(intptr_t)o + 32) = parent;
}
int64_t jc_doc_dtpath_getPath(int64_t tp, int64_t dc, int64_t leaf) {
  int64_t o = new_obj("com/sun/source/util/DocTreePath");
  *(int64_t *)((char *)(intptr_t)o + 8) = tp;
  *(int64_t *)((char *)(intptr_t)o + 16) = dc;
  *(int64_t *)((char *)(intptr_t)o + 24) = leaf;
  return o;
}
int64_t jc_doc_dtpath_getPath2(int64_t parent, int64_t leaf) {
  int64_t o = new_obj("com/sun/source/util/DocTreePath");
  jc_doc_dtpath_init2(o, parent, leaf);
  return o;
}
int64_t jc_doc_dtpath_treePath(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0; }
int64_t jc_doc_dtpath_docComment(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 16) : 0; }
int64_t jc_doc_dtpath_leaf(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 24) : 0; }
int64_t jc_doc_dtpath_parent(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 32) : 0; }
int64_t jc_doc_dtpath_iterator(int64_t o) { (void)o; return new_list(); }

/* ---------------------------------------------------- javadoc task engine */
typedef struct doc_task_state {
  dstrs options;
  dstrs modules;
  dptrs units;
  int64_t out_writer;
  int64_t file_manager;
  int64_t listener;
  int64_t doclet_class;
  int64_t locale;
} doc_task_state;

static doc_task_state *doc_task_of(int64_t o) {
  if (!o) return NULL;
  return *(doc_task_state **)((char *)(intptr_t)o + 8);
}

static int32_t call0_i32(int64_t obj, const char *name, const char *desc, int32_t def) {
  void *fn = method_fn(obj, name, desc);
  if (!fn) return def;
  return ((int32_t (*)(int64_t))fn)(obj);
}
static int32_t call2_i32(int64_t obj, const char *name, const char *desc, int64_t a, int64_t b, int32_t def) {
  void *fn = method_fn(obj, name, desc);
  if (!fn) return def;
  return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(obj, a, b);
}

static int mkdir_p(const char *path) {
  if (!path || !*path) return 0;
  char tmp[4096];
  size_t n = strlen(path);
  if (n >= sizeof tmp) return -1;
  memcpy(tmp, path, n + 1);
  for (size_t i = 1; i < n; i++) {
    if (tmp[i] == '/' || tmp[i] == '\\') {
      char c = tmp[i]; tmp[i] = 0;
      DOC_MKDIR(tmp, 0777);
      tmp[i] = c;
    }
  }
  DOC_MKDIR(tmp, 0777);
  return 0;
}

static void write_file_dirs(const char *path, const char *data, size_t len) {
  char dir[4096];
  snprintf(dir, sizeof dir, "%s", path);
  char *slash = strrchr(dir, '/');
  if (slash) { *slash = 0; mkdir_p(dir); }
  FILE *f = fopen(path, "wb");
  if (!f) return;
  if (len) fwrite(data, 1, len, f);
  fclose(f);
}

static void doc_write_text(int64_t writer, const char *text, size_t n) {
  if (!writer) {
    if (n) fwrite(text, 1, n, stdout);
    fflush(stdout);
    return;
  }
  jc_class *k = jc_class_of(writer);
  void *fn = jc_reflect_method_fn(k, "write", "(Ljava/lang/String;)V");
  if (fn) {
    ((void (*)(int64_t, int64_t))fn)(writer, dstr_n(text, n));
    return;
  }
  jc_writer_write_bytes(writer, (const uint8_t *)text, (int32_t)n);
}

typedef struct diag_state_local {
  int32_t kind;
  int32_t _pad;
  int64_t source, message, code, position, end_position, line, column;
} diag_state_local;

static void doc_emit_diag(doc_ctx *ctx, int32_t kind, const char *msg) {
  if (!ctx) return;
  int64_t d = new_obj("jc/CompilerDiagnostic");
  diag_state_local *st = (diag_state_local *)GC_MALLOC(sizeof(diag_state_local));
  st->kind = kind;
  st->source = 0;
  st->message = dstr(msg ? msg : "");
  st->code = dstr(kind == 0 ? "javadoc.error" : "javadoc.warn");
  st->position = -1; st->end_position = -1; st->line = -1; st->column = -1;
  *(diag_state_local **)((char *)(intptr_t)d + 8) = st;
  if (ctx->listener) jc_tool_dl_report(ctx->listener, d);
  char buf[4096];
  const char *prefix = kind == 0 ? "error: " : kind == 1 ? "warning: " : "note: ";
  int n = snprintf(buf, sizeof buf, "%s%s\n", prefix, msg ? msg : "");
  if (n > 0) doc_write_text(ctx->out_writer, buf, (size_t)n);
}

void jc_doc_reporter_print2(int64_t self, int64_t kind, int64_t msg) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  int32_t k = (int32_t)jc_enum_ordinal(kind);
  char *s = dutf8(msg);
  doc_emit_diag(ctx, k <= 2 ? k : 3, s ? s : "");
}
void jc_doc_reporter_print3p(int64_t self, int64_t kind, int64_t path, int64_t msg) {
  (void)path;
  jc_doc_reporter_print2(self, kind, msg);
}
void jc_doc_reporter_print3e(int64_t self, int64_t kind, int64_t elem, int64_t msg) {
  (void)elem;
  jc_doc_reporter_print2(self, kind, msg);
}
void jc_doc_reporter_print6(int64_t self, int64_t kind, int64_t target,
                            int32_t a, int32_t b, int32_t c, int64_t msg) {
  (void)target; (void)a; (void)b; (void)c;
  jc_doc_reporter_print2(self, kind, msg);
}
static int64_t doc_pw_for(int64_t writer) {
  if (writer && jc_class_of(writer) && strcmp(jc_class_of(writer)->name, "java/io/PrintWriter") == 0)
    return writer;
  int64_t pw = new_obj("java/io/PrintWriter");
  if (writer) jc_writer_wrap(pw, writer);
  else jc_writer_stream_init(pw, jc_system_out());
  return pw;
}
int64_t jc_doc_reporter_stdwriter(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  return doc_pw_for(ctx ? ctx->out_writer : 0);
}
int64_t jc_doc_reporter_diagwriter(int64_t self) {
  (void)self;
  return doc_pw_for(0);
}

/* DocletEnvironment */
static int64_t doc_env_make(int64_t ctxptr, const char *cls) {
  int64_t o = new_obj(cls);
  *(void **)((char *)(intptr_t)o + 8) = (void *)(intptr_t)ctxptr;
  return o;
}
int64_t jc_doc_env_specified(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  int64_t s = new_set();
  if (ctx) for (int i = 0; i < ctx->nroots; i++) jc_set_add(s, doc_elem_obj(ctx->roots[i]));
  return s;
}
int64_t jc_doc_env_included(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  int64_t s = new_set();
  if (ctx) for (int i = 0; i < ctx->nelems; i++) jc_set_add(s, doc_elem_obj(ctx->elems[i]));
  return s;
}
int64_t jc_doc_env_doctrees(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  int64_t o = new_obj("com/sun/source/util/DocTrees");
  *(void **)((char *)(intptr_t)o + 8) = ctx;
  return o;
}
int64_t jc_doc_env_elements(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  return doc_env_make((int64_t)(intptr_t)ctx, "jc/ElementsImpl");
}
int64_t jc_doc_env_types(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  return doc_env_make((int64_t)(intptr_t)ctx, "jc/TypesImpl");
}
int32_t jc_doc_env_isincluded(int64_t self, int64_t elem) {
  (void)self; (void)elem;
  return 1;
}
int32_t jc_doc_env_isselected(int64_t self, int64_t elem) { return jc_doc_env_isincluded(self, elem); }
int64_t jc_doc_env_fm(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  return ctx ? ctx->file_manager : 0;
}
int64_t jc_doc_env_sourceversion(int64_t self) {
  doc_ctx *ctx = doc_ctx_of_self(self);
  return jc_sourceversion_const(ctx ? ctx->source_version : 21);
}
int64_t jc_doc_env_modulemode(int64_t self) { (void)self; return jc_doc_modemode_const(0); }
int64_t jc_doc_env_filekind(int64_t self, int64_t te) {
  (void)self; (void)te;
  return jc_tool_jfo_kind_const(0);
}

/* Doclet.Option */
int32_t jc_doc_opt_argcount(int64_t self) {
  return call0_i32(self, "getArgumentCount", "()I", 0);
}
int64_t jc_doc_opt_description(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getDescription", "()Ljava/lang/String;", &v)) return v;
  return dstr("");
}
int64_t jc_doc_opt_kind(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getKind", "()Ljdk/javadoc/doclet/Doclet$Option$Kind;", &v)) return v;
  return jc_doc_optkind_const(1);
}
int64_t jc_doc_opt_names(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getNames", "()Ljava/util/List;", &v)) return v;
  return new_list();
}
int64_t jc_doc_opt_parameters(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getParameters", "()Ljava/lang/String;", &v)) return v;
  return dstr("");
}
int32_t jc_doc_opt_process(int64_t self, int64_t name, int64_t args) {
  return call2_i32(self, "process", "(Ljava/lang/String;Ljava/util/List;)Z", name, args, 0);
}

/* Doclet static-surface helpers for Java callers holding a Doclet reference. */
int64_t jc_doc_doclet_getName(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getName", "()Ljava/lang/String;", &v)) return v;
  return dstr("");
}
int64_t jc_doc_doclet_getOptions(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getSupportedOptions", "()Ljava/util/Set;", &v)) return v;
  return new_set();
}
int64_t jc_doc_doclet_getVersion(int64_t self) {
  int64_t v = 0;
  if (call0(self, "getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;", &v)) return v;
  return jc_sourceversion_const(21);
}

/* DocumentationTool entry points */
static doc_task_state *doc_task_new(void) {
  int64_t o = new_obj("jdk/javadoc/internal/api/JavadocTaskImpl");
  doc_task_state *st = (doc_task_state *)GC_MALLOC(sizeof(doc_task_state));
  *(doc_task_state **)((char *)(intptr_t)o + 8) = st;
  return st;
}

int64_t jc_doc_getTask(int64_t self, int64_t writer, int64_t fm, int64_t listener,
                       int64_t doclet_class, int64_t options, int64_t units) {
  (void)self; (void)doclet_class;
  int64_t o = new_obj("jdk/javadoc/internal/api/JavadocTaskImpl");
  doc_task_state *st = (doc_task_state *)GC_MALLOC(sizeof(doc_task_state));
  read_strings(options, &st->options);
  read_objects(units, &st->units);
  st->out_writer = writer;
  st->file_manager = fm;
  st->listener = listener;
  st->doclet_class = doclet_class;
  *(doc_task_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}
int64_t jc_doc_getTask_legacy(int64_t self, int64_t writer, int64_t fm, int64_t listener,
                              int64_t options, int64_t classes, int64_t units) {
  (void)classes;
  return jc_doc_getTask(self, writer, fm, listener, 0, options, units);
}
void jc_doc_task_addModules(int64_t self, int64_t modules) {
  doc_task_state *st = doc_task_of(self);
  if (st) read_strings(modules, &st->modules);
}
void jc_doc_task_setLocale(int64_t self, int64_t locale) {
  doc_task_state *st = doc_task_of(self);
  if (st) st->locale = locale;
}
int32_t jc_doc_isSupportedOption(int64_t self, int64_t option) {
  (void)self;
  char *opt = dutf8(option);
  if (!opt || !*opt) return -1;
  if (strcmp(opt, "-d") == 0 || strcmp(opt, "-doclet") == 0 ||
      strcmp(opt, "-sourcepath") == 0 || strcmp(opt, "-classpath") == 0 ||
      strcmp(opt, "-cp") == 0 || strcmp(opt, "-encoding") == 0 ||
      strcmp(opt, "-locale") == 0 || strcmp(opt, "-windowtitle") == 0 ||
      strcmp(opt, "-doctitle") == 0) return 1;
  if (strcmp(opt, "-quiet") == 0 || strcmp(opt, "-verbose") == 0 ||
      strcmp(opt, "-version") == 0 || strcmp(opt, "--version") == 0 ||
      strcmp(opt, "-help") == 0 || strcmp(opt, "--help") == 0 ||
      strcmp(opt, "-author") == 0 || strcmp(opt, "-nodeprecated") == 0) return 0;
  return -1;
}
int64_t jc_doc_name(int64_t self) { (void)self; return dstr("javadoc"); }

/* Filer/reporter writer helpers for standard HTML output. */
static void doc_write_fm_file(doc_ctx *ctx, const char *rel, const char *data, size_t len) {
  if (!rel || !*rel) return;
  if (ctx && ctx->out_writer && !ctx->file_manager) {
    /* fall through to filesystem */
  }
  int64_t fm = ctx ? ctx->file_manager : 0;
  int64_t loc = jc_tool_stdloc_const(0);
  int64_t fo = 0;
  if (fm) {
    fo = jc_tool_fm_getFileForOutput(fm, loc, dstr(""), dstr(rel), 0);
  }
  if (fo) {
    void *fn = jc_reflect_method_fn(jc_class_of(fo), "openOutputStream", "()Ljava/io/OutputStream;");
    if (fn) {
      int64_t os = ((int64_t (*)(int64_t))fn)(fo);
      if (os) {
        jc_class *ok = jc_class_of(os);
        void *w = jc_reflect_method_fn(ok, "write", "([B)V");
        if (w) {
          jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)len, 1);
          memcpy(a->data, data, len);
          ((void (*)(int64_t, int64_t))w)(os, (int64_t)(intptr_t)a);
        }
      }
    }
    char *path = dutf8(jc_tool_fo_getName(fo));
    if (path && *path && path[0] != '/') {
      /* custom in-memory file manager has no filesystem path */
    }
    (void)path;
    return;
  }
  /* Standard location is filesystem-backed; use location directory if set. */
  dstrs dirs = {0};
  if (fm) {
    int64_t list = jc_tool_sfm_getLocation(fm, jc_tool_stdloc_const(0));
    dptrs objs = {0};
    read_objects(list, &objs);
    for (int i = 0; i < objs.n; i++) {
      int64_t v = (int64_t)(intptr_t)objs.v[i];
      if (jc_class_of(v) && strcmp(jc_class_of(v)->name, "java/io/File") == 0) {
        char *p = dutf8(jc_file_getPath(v));
        if (p) ds_pushc(&dirs, p);
      }
    }
  }
  char path[4096];
  if (dirs.n > 0) snprintf(path, sizeof path, "%s/%s", dirs.v[0], rel);
  else snprintf(path, sizeof path, "%s", rel);
  write_file_dirs(path, data, len);
}

static char *doc_option_value(doc_task_state *st, const char *opt) {
  for (int i = 0; i + 1 < st->options.n; i++) {
    if (strcmp(st->options.v[i], opt) == 0) return st->options.v[i + 1];
  }
  return NULL;
}
static void doc_html_escape(const char *s, char *out, size_t cap) {
  size_t o = 0;
  for (; s && *s && o + 8 < cap; s++) {
    if (*s == '&') { memcpy(out + o, "&amp;", 5); o += 5; }
    else if (*s == '<') { memcpy(out + o, "&lt;", 4); o += 4; }
    else if (*s == '>') { memcpy(out + o, "&gt;", 4); o += 4; }
    else out[o++] = *s;
  }
  out[o] = 0;
}

static int elem_is_top(doc_elem *e) {
  return e && (!e->enclosing || e->enclosing->kind == 0);
}
static void doc_standard_html(doc_ctx *ctx, doc_task_state *st, const char *out_dir) {
  if (!ctx) return;
  /* index */
  char buf[8192];
  snprintf(buf, sizeof buf, "<!DOCTYPE HTML><html><head><title>API documentation</title></head><body><h1>API documentation</h1><ul>");
  for (int i = 0; i < ctx->ntypes; i++) {
    doc_elem *e = ctx->types[i];
    if (!elem_is_top(e)) continue;
    char esc[512]; doc_html_escape(e->qualified, esc, sizeof esc);
    char add[1024]; int n = snprintf(add, sizeof add, "<li><a href=\"%s.html\">%s</a></li>", e->qualified, esc);
    if (strlen(buf) + (size_t)n + 2 < sizeof buf) strcat(buf, add);
  }
  strcat(buf, "</ul></body></html>\n");
  char path[4096];
  if (out_dir && *out_dir) snprintf(path, sizeof path, "%s/index.html", out_dir);
  else snprintf(path, sizeof path, "index.html");
  if (out_dir && *out_dir) mkdir_p(out_dir);
  write_file_dirs(path, buf, strlen(buf));
  for (int i = 0; i < ctx->nelems; i++) {
    doc_elem *e = ctx->elems[i];
    if (!e->is_type || !elem_is_top(e)) continue;
    char esc[512]; doc_html_escape(e->qualified, esc, sizeof esc);
    char body[8192];
    int n = snprintf(body, sizeof body, "<!DOCTYPE HTML><html><head><title>%s</title></head><body><h1>%s</h1>",
                     esc, esc);
    if (e->doc) {
      char desc[2048]; doc_html_escape(e->doc, desc, sizeof desc);
      n += snprintf(body + n, sizeof body - (size_t)n, "<div class=\"block\">%s</div>", desc);
    }
    n += snprintf(body + n, sizeof body - (size_t)n, "<h2>Summary</h2><ul>");
    for (int j = 0; j < e->nchildren; j++) {
      doc_elem *c = e->children[j];
      if (c->kind != 10 && c->kind != 11 && c->kind != 6 && c->kind != 5) continue;
      char cesc[512]; doc_html_escape(c->simple, cesc, sizeof cesc);
      n += snprintf(body + n, sizeof body - (size_t)n, "<li>%s</li>", cesc);
    }
    n += snprintf(body + n, sizeof body - (size_t)n, "</ul></body></html>\n");
    if (out_dir && *out_dir) snprintf(path, sizeof path, "%s/%s.html", out_dir, e->qualified);
    else snprintf(path, sizeof path, "%s.html", e->qualified);
    write_file_dirs(path, body, (size_t)n);
  }
  /* honour a custom file manager output if there is no -d directory */
  if ((!out_dir || !*out_dir) && ctx->file_manager) {
    /* output already written relative to cwd; also route index via fm */
    doc_write_fm_file(ctx, "index.html", buf, strlen(buf));
  }
  (void)st;
}

static int doc_option_present(doc_task_state *st, const char *opt) {
  for (int i = 0; i < st->options.n; i++) if (strcmp(st->options.v[i], opt) == 0) return 1;
  return 0;
}

int64_t jc_doc_task_call(int64_t self) {
  doc_task_state *st = doc_task_of(self);
  doc_ctx *ctx = (doc_ctx *)GC_MALLOC(sizeof(doc_ctx));
  ctx->file_manager = st->file_manager;
  ctx->listener = st->listener;
  ctx->out_writer = st->out_writer;
  ctx->locale = st->locale;
  ctx->source_version = 21;
  for (int i = 0; i < st->options.n; i++) {
    const char *o = st->options.v[i];
    if (strcmp(o, "--release") == 0 && i + 1 < st->options.n) {
      int v = atoi(st->options.v[i + 1]);
      if (v > 0) ctx->source_version = v;
    }
  }
  for (int i = 0; i < st->units.n; i++) {
    int64_t fo = (int64_t)(intptr_t)st->units.v[i];
    if (!fo) continue;
    int64_t cs = jc_tool_fo_getCharContent(fo, 1);
    char *src = dutf8(cs);
    char *path = dutf8(jc_tool_fo_getName(fo));
    doc_parse_source(ctx, path ? path : "", fo, src ? src : "", src ? strlen(src) : 0);
  }
  /* instantiate doclet */
  int64_t doclet = 0;
  jc_class *dk = (jc_class *)(intptr_t)st->doclet_class;
  if (dk && strcmp(dk->name, "jdk/javadoc/internal/doclets/formats/html/HtmlDoclet") != 0) {
    int64_t obj = 0;
    if (jc_reflect_new_instance_noarg(dk, &obj) && obj) doclet = obj;
  }
  int64_t reporter = doc_env_make((int64_t)(intptr_t)ctx, "jc/ReporterImpl");
  int64_t env = doc_env_make((int64_t)(intptr_t)ctx, "jc/DocletEnvironmentImpl");
  int ok = 1;
  int ran_doclet = 0;
  if (doclet) {
    int64_t locale = st->locale ? st->locale : jc_locale_getDefault();
    void *initfn = method_fn(doclet, "init", "(Ljava/util/Locale;Ljdk/javadoc/doclet/Reporter;)V");
    if (initfn) ((void (*)(int64_t, int64_t, int64_t))initfn)(doclet, locale, reporter);
    /* custom options */
    int64_t opts_set = 0;
    if (call0(doclet, "getSupportedOptions", "()Ljava/util/Set;", &opts_set) && opts_set) {
      dptrs opts = {0};
      read_objects(opts_set, &opts);
      for (int i = 0; i < opts.n; i++) {
        int64_t opt = (int64_t)(intptr_t)opts.v[i];
        int64_t names = jc_doc_opt_names(opt);
        dstrs nm = {0};
        read_strings(names, &nm);
        for (int j = 0; j < st->options.n; j++) {
          const char *tok = st->options.v[j];
          int match = 0;
          for (int k = 0; k < nm.n; k++) {
            if (strcmp(tok, nm.v[k]) == 0) { match = 1; break; }
            if (nm.v[k][0] != '-' && tok[0] == '-' && strcmp(tok + 1, nm.v[k]) == 0) { match = 1; break; }
          }
          if (!match) continue;
          int argc = jc_doc_opt_argcount(opt);
          if (argc < 0) argc = 0;
          if (argc > 8) argc = 8;
          int64_t args = new_list();
          for (int a = 0; a < argc && j + 1 < st->options.n; a++) {
            list_add(args, dstr(st->options.v[++j]));
          }
          jc_doc_opt_process(opt, dstr(tok), args);
        }
      }
    }
    void *runfn = method_fn(doclet, "run", "(Ljdk/javadoc/doclet/DocletEnvironment;)Z");
    if (runfn) {
      ok = ((int32_t (*)(int64_t, int64_t))runfn)(doclet, env) != 0;
      ran_doclet = 1;
    }
  }
  if (!ran_doclet) {
    const char *out_dir = doc_option_value(st, "-d");
    doc_standard_html(ctx, st, out_dir ? out_dir : ".");
  }
  (void)doc_option_present;
  jc_class *bool_cls = jc_class_for_name("java/lang/Boolean");
  return jc_box(bool_cls, ok ? 1 : 0);
}

int32_t jc_doc_run(int64_t self, int64_t in, int64_t out_stream, int64_t err_stream, int64_t args_arr) {
  (void)self; (void)in; (void)err_stream;
  int64_t task = 0;
  /* Build a task directly from argv: parse options and source files. */
  int64_t ts = new_obj("jdk/javadoc/internal/api/JavadocTaskImpl");
  doc_task_state *st = (doc_task_state *)GC_MALLOC(sizeof(doc_task_state));
  *(doc_task_state **)((char *)(intptr_t)ts + 8) = st;
  st->out_writer = 0;
  (void)task;
  jc_array *arr = (jc_array *)(intptr_t)args_arr;
  int64_t *slots = arr ? (int64_t *)arr->data : NULL;
  int32_t n = arr ? arr->length : 0;
  /* Wrap the output stream as a Writer so diagnostics/HTML capture works. */
  if (out_stream) {
    int64_t w = new_obj("java/io/OutputStreamWriter");
    jc_writer_stream_init(w, out_stream);
    st->out_writer = w;
  }
  int64_t units = new_list();
  for (int32_t i = 0; i < n; i++) {
    char *a = dutf8(slots[i]);
    if (!a) continue;
    if (strcmp(a, "-d") == 0 || strcmp(a, "-sourcepath") == 0 ||
        strcmp(a, "-classpath") == 0 || strcmp(a, "-cp") == 0 ||
        strcmp(a, "-encoding") == 0 || strcmp(a, "-locale") == 0 ||
        strcmp(a, "-windowtitle") == 0 || strcmp(a, "-doctitle") == 0 ||
        strcmp(a, "-doclet") == 0) {
      ds_pushc(&st->options, a);
      if (i + 1 < n) {
        char *v = dutf8(slots[++i]);
        ds_pushc(&st->options, v ? v : "");
      }
      continue;
    }
    if (a[0] == '-') { ds_pushc(&st->options, a); continue; }
    /* source file path */
    jc_class *k = jc_class_for_name("com/sun/tools/javac/file/RegularFileObject");
    if (!k) continue;
    int64_t fo = (int64_t)(intptr_t)jc_alloc(k);
    char *uri_s = NULL;
    size_t ul = strlen(a) + 16;
    uri_s = (char *)GC_MALLOC(ul);
    if (a[0] == '/') snprintf(uri_s, ul, "file://%s", a);
    else snprintf(uri_s, ul, "file:/%s", a);
    jc_class *uk = jc_class_for_name("java/net/URI");
    int64_t u = (int64_t)(intptr_t)jc_alloc(uk);
    jc_uri_init(u, dstr(uri_s));
    *(int64_t *)((char *)(intptr_t)fo + 8) = u;
    *(int64_t *)((char *)(intptr_t)fo + 16) = jc_tool_jfo_kind_const(0);
    list_add(units, fo);
  }
  st->units.n = 0;
  read_objects(units, &st->units);
  jc_doc_task_call(ts);
  return 0;
}

/* ------------------------------------------------ processor environments */
typedef struct jc_proc_ctx {
  doc_ctx *doc;
  task_state *ts;
  int round_over;
  int errors;
  char *gen_dir;
  dstrs gen_files;
} jc_proc_ctx;

static jc_proc_ctx *proc_of(int64_t self) {
  if (!self) return NULL;
  return *(jc_proc_ctx **)((char *)(intptr_t)self + 8);
}
static jc_proc_ctx *proc_env_ctx(int64_t self) {
  if (!self) return NULL;
  jc_class *k = jc_class_of(self);
  if (k && strcmp(k->name, "jc/ProcessingEnvironmentImpl") == 0)
    return *(jc_proc_ctx **)((char *)(intptr_t)self + 16);
  return proc_of(self);
}

int64_t jc_proc_env_options(int64_t self) {
  jc_proc_ctx *pc = proc_env_ctx(self);
  int64_t m = new_map();
  if (!pc || !pc->ts) return m;
  for (int i = 0; i < pc->ts->options.n; i++) {
    const char *o = pc->ts->options.v[i];
    if (strncmp(o, "-A", 2) == 0) {
      const char *eq = strchr(o + 2, '=');
      if (eq) {
        char *k = (char *)GC_MALLOC((size_t)(eq - (o + 2)) + 1);
        memcpy(k, o + 2, (size_t)(eq - (o + 2)));
        k[eq - (o + 2)] = 0;
        jc_map_put(m, dstr(k), dstr(eq + 1));
      } else {
        jc_map_put(m, dstr(o + 2), dstr(""));
      }
    }
  }
  return m;
}
int64_t jc_proc_env_messager(int64_t self) {
  jc_proc_ctx *pc = proc_env_ctx(self);
  int64_t o = new_obj("jc/MessagerImpl");
  *(void **)((char *)(intptr_t)o + 8) = pc;
  return o;
}
int64_t jc_proc_env_filer(int64_t self) {
  jc_proc_ctx *pc = proc_env_ctx(self);
  int64_t o = new_obj("jc/FilerImpl");
  *(void **)((char *)(intptr_t)o + 8) = pc;
  return o;
}
int64_t jc_proc_env_locale(int64_t self) {
  jc_proc_ctx *pc = proc_env_ctx(self);
  if (pc && pc->ts && pc->ts->locale) return pc->ts->locale;
  return jc_locale_getDefault();
}

void jc_proc_round_over_impl(int64_t self, int over) {
  jc_proc_ctx *pc = proc_of(self);
  if (pc) pc->round_over = over;
}
int32_t jc_proc_round_over(int64_t self) {
  jc_proc_ctx *pc = proc_of(self);
  return pc ? pc->round_over : 0;
}
int32_t jc_proc_round_error(int64_t self) {
  jc_proc_ctx *pc = proc_of(self);
  return pc ? pc->errors : 0;
}
int64_t jc_proc_round_roots(int64_t self) {
  jc_proc_ctx *pc = proc_of(self);
  int64_t s = new_set();
  if (pc && pc->doc) {
    for (int i = 0; i < pc->doc->nroots; i++) jc_set_add(s, doc_elem_obj(pc->doc->roots[i]));
    for (int i = 0; i < pc->doc->ntypes; i++) {
      doc_elem *e = pc->doc->types[i];
      if (elem_is_top(e)) jc_set_add(s, doc_elem_obj(e));
    }
  }
  return s;
}
static const char *anno_name_from_arg(int64_t anno, int is_class) {
  if (!anno) return "";
  if (is_class) {
    jc_class *k = (jc_class *)(intptr_t)anno;
    return k->name ? k->name : "";
  }
  doc_elem *e = doc_elem_of(anno);
  if (e) return e->qualified ? e->qualified : e->simple;
  return "";
}
static int anno_names_match(const char *have, const char *want) {
  if (!have || !want || !*want) return 0;
  if (strcmp(have, want) == 0) return 1;
  const char *hs = strrchr(have, '/');
  if (hs && strcmp(hs + 1, want) == 0) return 1;
  const char *hd = strrchr(have, '.');
  if (hd && strcmp(hd + 1, want) == 0) return 1;
  const char *ws = strrchr(want, '/');
  if (ws && strcmp(have, ws + 1) == 0) return 1;
  const char *wd = strrchr(want, '.');
  if (wd && strcmp(have, wd + 1) == 0) return 1;
  return 0;
}
static int64_t proc_round_annotated_name(int64_t self, const char *name) {
  jc_proc_ctx *pc = proc_of(self);
  int64_t s = new_set();
  if (!pc || !pc->doc) return s;
  for (int i = 0; i < pc->doc->nelems; i++) {
    doc_elem *e = pc->doc->elems[i];
    for (int j = 0; j < e->annotations.n; j++) {
      if (anno_names_match(e->annotations.v[j], name)) {
        jc_set_add(s, doc_elem_obj(e));
        break;
      }
    }
  }
  return s;
}
int64_t jc_proc_round_annotated(int64_t self, int64_t anno) {
  return proc_round_annotated_name(self, anno_name_from_arg(anno, 0));
}
int64_t jc_proc_round_annotatedClass(int64_t self, int64_t anno) {
  return proc_round_annotated_name(self, anno_name_from_arg(anno, 1));
}
int64_t jc_proc_round_emptySet(int64_t self, int64_t arg) {
  (void)self; (void)arg;
  return new_set();
}

static void proc_message(jc_proc_ctx *pc, int32_t kind, const char *msg) {
  if (kind == 0) pc->errors++;
  if (pc->doc) doc_emit_diag(pc->doc, kind, msg);
  else fprintf(stderr, "%s\n", msg ? msg : "");
}
void jc_proc_msg2(int64_t self, int64_t kind, int64_t msg) {
  jc_proc_ctx *pc = proc_of(self);
  if (!pc) return;
  proc_message(pc, (int32_t)jc_enum_ordinal(kind), dutf8(msg));
}
void jc_proc_msg3(int64_t self, int64_t kind, int64_t msg, int64_t elem) {
  (void)elem;
  jc_proc_msg2(self, kind, msg);
}
void jc_proc_msg4(int64_t self, int64_t kind, int64_t msg, int64_t elem, int64_t anno) {
  (void)elem; (void)anno;
  jc_proc_msg2(self, kind, msg);
}
void jc_proc_msg5(int64_t self, int64_t kind, int64_t msg, int64_t elem, int64_t anno, int64_t val) {
  (void)elem; (void)anno; (void)val;
  jc_proc_msg2(self, kind, msg);
}
void jc_proc_msg1_printError(int64_t self, int64_t msg) {
  jc_proc_ctx *pc = proc_of(self);
  if (pc) proc_message(pc, 0, dutf8(msg));
}
void jc_proc_msg2_printError(int64_t self, int64_t msg, int64_t elem) {
  (void)elem;
  jc_proc_msg1_printError(self, msg);
}
void jc_proc_msg1_printWarning(int64_t self, int64_t msg) {
  jc_proc_ctx *pc = proc_of(self);
  if (pc) proc_message(pc, 1, dutf8(msg));
}
void jc_proc_msg2_printWarning(int64_t self, int64_t msg, int64_t elem) {
  (void)elem;
  jc_proc_msg1_printWarning(self, msg);
}
void jc_proc_msg1_printNote(int64_t self, int64_t msg) {
  jc_proc_ctx *pc = proc_of(self);
  if (pc) proc_message(pc, 3, dutf8(msg));
}
void jc_proc_msg2_printNote(int64_t self, int64_t msg, int64_t elem) {
  (void)elem;
  jc_proc_msg1_printNote(self, msg);
}

static int64_t make_fo_path(const char *path, int kind) {
  char abs[4096];
  if (path[0] == '/') snprintf(abs, sizeof abs, "%s", path);
  else {
    char cwd[2048];
    if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
    snprintf(abs, sizeof abs, "%s/%s", cwd, path);
  }
  char uri_s[4200];
#ifdef _WIN32
  snprintf(uri_s, sizeof uri_s, "file:/%s", abs);
#else
  snprintf(uri_s, sizeof uri_s, "file://%s", abs);
#endif
  int64_t u = new_obj("java/net/URI");
  jc_uri_init(u, dstr(uri_s));
  int64_t fo = new_obj("com/sun/tools/javac/file/RegularFileObject");
  *(int64_t *)((char *)(intptr_t)fo + 8) = u;
  *(int64_t *)((char *)(intptr_t)fo + 16) = jc_tool_jfo_kind_const(kind);
  return fo;
}
static void path_dirs(const char *path) {
  char dir[4096];
  snprintf(dir, sizeof dir, "%s", path);
  for (size_t i = strlen(dir); i > 0; i--) {
    if (dir[i] == '/') { dir[i] = 0; mkdir_p(dir); break; }
  }
}
static char *name_to_path(jc_proc_ctx *pc, const char *name, const char *ext) {
  if (!pc->gen_dir) return ddup(name);
  char buf[4096];
  size_t o = (size_t)snprintf(buf, sizeof buf, "%s/%s", pc->gen_dir, name ? name : "Unknown");
  for (size_t i = (size_t)strlen(pc->gen_dir) + 1; buf[i] && o + 8 < sizeof buf; i++) {
    if (buf[i] == '.') buf[i] = '/';
  }
  snprintf(buf + strlen(buf), sizeof buf - strlen(buf), "%s", ext ? ext : "");
  return ddup(buf);
}
int64_t jc_proc_filer_source(int64_t self, int64_t name, int64_t orig) {
  (void)orig;
  jc_proc_ctx *pc = proc_of(self);
  char *n = dutf8(name);
  char *path = name_to_path(pc, n ? n : "Unknown", ".java");
  path_dirs(path);
  if (pc) ds_pushc(&pc->gen_files, path);
  return make_fo_path(path, 0);
}
int64_t jc_proc_filer_class(int64_t self, int64_t name, int64_t orig) {
  (void)orig;
  jc_proc_ctx *pc = proc_of(self);
  char *n = dutf8(name);
  char *path = name_to_path(pc, n ? n : "Unknown", ".class");
  path_dirs(path);
  if (pc) ds_pushc(&pc->gen_files, path);
  return make_fo_path(path, 1);
}
int64_t jc_proc_filer_resource(int64_t self, int64_t loc, int64_t pkg, int64_t name, int64_t orig) {
  (void)loc; (void)orig;
  jc_proc_ctx *pc = proc_of(self);
  char *p = dutf8(pkg), *n = dutf8(name);
  char rel[2048];
  if (p && *p) snprintf(rel, sizeof rel, "%s/%s", p, n ? n : "res");
  else snprintf(rel, sizeof rel, "%s", n ? n : "res");
  char path[4096];
  snprintf(path, sizeof path, "%s/%s", pc && pc->gen_dir ? pc->gen_dir : ".", rel);
  for (char *q = path + (pc && pc->gen_dir ? strlen(pc->gen_dir) + 1 : 2); *q; q++)
    if (*q == '.') { /* package dots already slash? */ }
  path_dirs(path);
  if (pc) ds_pushc(&pc->gen_files, path);
  return make_fo_path(path, 3);
}
int64_t jc_proc_filer_getresource(int64_t self, int64_t loc, int64_t pkg, int64_t name) {
  (void)self; (void)loc; (void)pkg; (void)name;
  return 0;
}

/* Some shared model fallback symbols with arities not emitted by the stubs. */
void jc_model_noop2_3(int64_t a, int64_t b, int64_t c) { (void)a; (void)b; (void)c; }

/* ------------------------------------------------------ in-process javac */
typedef struct cbytes { uint8_t *p; int n, cap; } cbytes;
static void cb_reserve(cbytes *b, int add) {
  if (b->n + add <= b->cap) return;
  int cap = b->cap ? b->cap * 2 : 128;
  while (cap < b->n + add) cap *= 2;
  uint8_t *np = (uint8_t *)GC_MALLOC((size_t)cap);
  if (b->n) memcpy(np, b->p, (size_t)b->n);
  b->p = np; b->cap = cap;
}
static void cb_u1(cbytes *b, int v) { cb_reserve(b, 1); b->p[b->n++] = (uint8_t)(v & 0xff); }
static void cb_u2(cbytes *b, int v) { cb_reserve(b, 2); b->p[b->n++] = (uint8_t)((v >> 8) & 0xff); b->p[b->n++] = (uint8_t)(v & 0xff); }
static void cb_u4(cbytes *b, uint32_t v) {
  cb_reserve(b, 4);
  b->p[b->n++] = (uint8_t)((v >> 24) & 0xff); b->p[b->n++] = (uint8_t)((v >> 16) & 0xff);
  b->p[b->n++] = (uint8_t)((v >> 8) & 0xff); b->p[b->n++] = (uint8_t)(v & 0xff);
}
static void cb_bytes(cbytes *b, const void *p, int n) { cb_reserve(b, n); if (n) memcpy(b->p + b->n, p, (size_t)n); b->n += n; }

typedef struct cpent { uint8_t tag; char *utf; int a, b; int64_t num; } cpent;
typedef struct cpool { cpent *v; int n, cap; } cpool;
static int cp_add(cpool *cp, cpent e) {
  if (cp->n == 0) {
    cp->cap = 16;
    cp->v = (cpent *)GC_MALLOC(sizeof(cpent) * (size_t)cp->cap);
    memset(&cp->v[0], 0, sizeof(cpent));
    cp->n = 1;
  }
  if (cp->n == cp->cap) {
    int cap = cp->cap ? cp->cap * 2 : 64;
    cpent *nv = (cpent *)GC_MALLOC(sizeof(cpent) * (size_t)cap);
    if (cp->n) memcpy(nv, cp->v, sizeof(cpent) * (size_t)cp->n);
    cp->v = nv; cp->cap = cap;
  }
  cp->v[cp->n] = e;
  return cp->n++;
}
static int cp_utf8(cpool *cp, const char *s) {
  for (int i = 1; i < cp->n; i++)
    if (cp->v[i].tag == 1 && strcmp(cp->v[i].utf, s ? s : "") == 0) return i;
  cpent e; memset(&e, 0, sizeof e); e.tag = 1; e.utf = ddup(s ? s : "");
  return cp_add(cp, e);
}
static int cp_class(cpool *cp, const char *name) {
  int u = cp_utf8(cp, name);
  for (int i = 1; i < cp->n; i++)
    if (cp->v[i].tag == 7 && cp->v[i].a == u) return i;
  cpent e; memset(&e, 0, sizeof e); e.tag = 7; e.a = u;
  return cp_add(cp, e);
}
static int cp_name_type(cpool *cp, const char *name, const char *desc) {
  int n = cp_utf8(cp, name), d = cp_utf8(cp, desc);
  for (int i = 1; i < cp->n; i++)
    if (cp->v[i].tag == 12 && cp->v[i].a == n && cp->v[i].b == d) return i;
  cpent e; memset(&e, 0, sizeof e); e.tag = 12; e.a = n; e.b = d;
  return cp_add(cp, e);
}
#define CP_INT 3
static int cp_int(cpool *cp, int64_t v) {
  cpent e; memset(&e, 0, sizeof e); e.tag = 3; e.num = v;
  return cp_add(cp, e);
}
static int cp_float(cpool *cp, int64_t bits) {
  cpent e; memset(&e, 0, sizeof e); e.tag = 4; e.num = bits;
  return cp_add(cp, e);
}
static int cp_long(cpool *cp, int64_t v) {
  cpent e; memset(&e, 0, sizeof e); e.tag = 5; e.num = v;
  int idx = cp_add(cp, e);
  cpent z; memset(&z, 0, sizeof z); cp_add(cp, z);
  return idx;
}
static int cp_double(cpool *cp, int64_t bits) {
  cpent e; memset(&e, 0, sizeof e); e.tag = 6; e.num = bits;
  int idx = cp_add(cp, e);
  cpent z; memset(&z, 0, sizeof z); cp_add(cp, z);
  return idx;
}
static int cp_string(cpool *cp, const char *s) {
  int u = cp_utf8(cp, s);
  for (int i = 1; i < cp->n; i++)
    if (cp->v[i].tag == 8 && cp->v[i].a == u) return i;
  cpent e; memset(&e, 0, sizeof e); e.tag = 8; e.a = u;
  return cp_add(cp, e);
}
static int cp_member(cpool *cp, int tag, const char *owner, const char *name, const char *desc) {
  int c = cp_class(cp, owner), nt = cp_name_type(cp, name, desc);
  for (int i = 1; i < cp->n; i++)
    if (cp->v[i].tag == tag && cp->v[i].a == c && cp->v[i].b == nt) return i;
  cpent e; memset(&e, 0, sizeof e); e.tag = (uint8_t)tag; e.a = c; e.b = nt;
  return cp_add(cp, e);
}
static int cp_field(cpool *cp, const char *owner, const char *name, const char *desc) {
  return cp_member(cp, 9, owner, name, desc);
}
static int cp_method(cpool *cp, const char *owner, const char *name, const char *desc) {
  return cp_member(cp, 10, owner, name, desc);
}

typedef struct cclass cclass;
typedef struct cunit cunit;
typedef struct cfield {
  char *name;
  char *type;
  char *desc;
  int access, is_static, is_final;
  int init_start, init_end; /* token range, -1 if none */
} cfield;
typedef struct cparam { char *name; char *type; } cparam;
typedef struct cmethod {
  char *name;
  char *ret;
  char *desc;
  int access, is_static, is_ctor, has_body;
  int body_start, body_end;
  cparam *params;
  int nparams;
  int tok_line, tok_col, tok_start, tok_end;
  cbytes code;
  int max_stack, max_locals;
  int unsupported;
} cmethod;

struct cclass {
  char *name;       /* internal name pkg/Name */
  char *simple;
  char *pkg;
  char *super_name;
  int access, is_iface, is_enum;
  dstrs ifaces;
  dstrs imports;
  cfield *fields; int nfields, cap_fields;
  cmethod *methods; int nmethods, cap_methods;
  int64_t file_obj;
  const char *src;
  size_t srclen;
  dtok *toks;
  int ntoks;
};

typedef struct cfileunit {
  const char *src;
  size_t srclen;
  dtok *toks;
  int ntoks;
  char *pkg;
  dstrs imports;
  cclass **classes;
  int nclasses, cap_classes;
  int64_t file_obj;
  char *path;
} cfileunit;

typedef struct cdiag_ctx {
  task_state *ts;
  int errors;
} cdiag_ctx;

static void c_emit_diag(cdiag_ctx *dc, int64_t file_obj, int kind, int line, int col,
                        int start, int end, const char *code, const char *msg) {
  if (!dc) return;
  if (kind == 0) dc->errors++;
  if (!dc->ts) return;
  int64_t d = new_obj("jc/CompilerDiagnostic");
  diag_state_local *st = (diag_state_local *)GC_MALLOC(sizeof(diag_state_local));
  st->kind = kind;
  st->source = file_obj;
  st->message = dstr(msg ? msg : "");
  st->code = dstr(code ? code : "compiler.err");
  st->position = start; st->end_position = end > start ? end : start + 1;
  st->line = line; st->column = col;
  *(diag_state_local **)((char *)(intptr_t)d + 8) = st;
  if (dc->ts->listener) jc_tool_dl_report(dc->ts->listener, d);
  else if (dc->ts->out_writer) {
    char buf[4096];
    const char *file = file_obj ? dutf8(jc_tool_fo_getName(file_obj)) : "";
    int n = snprintf(buf, sizeof buf, "%s:%d: %s: %s\n", file ? file : "", line,
                     kind == 0 ? "error" : "warning", msg ? msg : "");
    if (n > 0) doc_write_text(dc->ts->out_writer, buf, (size_t)n);
  } else {
    fprintf(stderr, "%s:%d: %s: %s\n", file_obj ? "" : "", line, kind == 0 ? "error" : "warning", msg ? msg : "");
  }
}

/* Declaration parser */
typedef struct cdeclp {
  cfileunit *u;
  int pos;
  cdiag_ctx *dc;
} cdeclp;

static dtok *ct(cdeclp *p) { return &p->u->toks[p->pos]; }
static int ctis(cdeclp *p, const char *s) { return strcmp(ct(p)->text, s) == 0; }
static int ctis_n(cdeclp *p, int n, const char *s) {
  int i = p->pos + n; if (i >= p->u->ntoks) i = p->u->ntoks - 1;
  return strcmp(p->u->toks[i].text, s) == 0;
}
static dtok *ctn(cdeclp *p, int n) {
  int i = p->pos + n; if (i >= p->u->ntoks) i = p->u->ntoks - 1;
  return &p->u->toks[i];
}
static dtok *cadv(cdeclp *p) {
  dtok *t = &p->u->toks[p->pos];
  if (p->pos < p->u->ntoks - 1) p->pos++;
  return t;
}
static int caccept(cdeclp *p, const char *s) {
  if (ctis(p, s)) { cadv(p); return 1; }
  return 0;
}
static void cskip_balanced(cdeclp *p, const char *open, const char *close) {
  if (!caccept(p, open)) return;
  int depth = 1;
  while (ct(p)->type != TK_EOF && depth > 0) {
    if (ctis(p, open)) depth++;
    else if (ctis(p, close)) depth--;
    cadv(p);
  }
}
static void cskip_annos(cdeclp *p) {
  while (ctis(p, "@")) {
    if (ctis_n(p, 1, "interface")) return;
    cadv(p);
    while (ct(p)->type == TK_IDENT) {
      cadv(p);
      if (ctis(p, ".")) cadv(p); else break;
    }
    if (ctis(p, "(")) cskip_balanced(p, "(", ")");
  }
}
static void cskip_mods(cdeclp *p, int *access) {
  static const struct { const char *n; int bit; } tab[] = {
      {"public", 0x0001}, {"private", 0x0002}, {"protected", 0x0004},
      {"static", 0x0008}, {"final", 0x0010}, {"synchronized", 0x0020},
      {"volatile", 0x0040}, {"transient", 0x0080}, {"native", 0x0100},
      {"abstract", 0x0400}, {"strictfp", 0x0800}, {"default", 0x10000}};
  for (;;) {
    if (ctis(p, "@")) {
      if (ctis_n(p, 1, "interface")) break;
      cskip_annos(p);
      continue;
    }
    if (ctis(p, "sealed") || ctis(p, "non-sealed")) { cadv(p); continue; }
    int hit = 0;
    for (size_t i = 0; i < sizeof(tab) / sizeof(tab[0]); i++) {
      if (strcmp(ct(p)->text, tab[i].n) == 0) {
        if (access) *access |= tab[i].bit;
        cadv(p); hit = 1; break;
      }
    }
    if (!hit) break;
  }
}
static char *c_parse_name(cdeclp *p, char sep) {
  char buf[1024]; size_t n = 0;
  while (ct(p)->type == TK_IDENT) {
    const char *t = ct(p)->text; size_t l = strlen(t);
    if (n + l + 2 >= sizeof buf) break;
    memcpy(buf + n, t, l); n += l; cadv(p);
    if (ctis(p, ".")) { buf[n++] = sep; cadv(p); }
    else break;
  }
  buf[n] = 0;
  return ddup(buf);
}
static void c_skip_generics(cdeclp *p) {
  if (!ctis(p, "<")) return;
  int depth = 0;
  while (ct(p)->type != TK_EOF) {
    if (ctis(p, "<")) depth++;
    else if (ctis(p, ">")) { depth--; cadv(p); if (depth <= 0) return; continue; }
    else if (ctis(p, ">>")) { depth -= 2; cadv(p); if (depth <= 0) return; continue; }
    cadv(p);
  }
}
static char *c_resolve_type(cclass *cls, const char *raw) {
  if (!raw) return ddup("java.lang.Object");
  size_t rn = strlen(raw);
  int dims = 0;
  while (rn >= 2 && raw[rn - 2] == '[' && raw[rn - 1] == ']') { dims++; rn -= 2; }
  if (dims > 0) {
    char base[1024]; if (rn >= sizeof base) rn = sizeof base - 1;
    memcpy(base, raw, rn); base[rn] = 0;
    char *b = c_resolve_type(cls, base);
    char *out = (char *)GC_MALLOC(strlen(b) + (size_t)dims * 2 + 1);
    strcpy(out, b);
    for (int i = 0; i < dims; i++) strcat(out, "[]");
    return out;
  }
  if (strcmp(raw, "boolean") == 0 || strcmp(raw, "byte") == 0 || strcmp(raw, "short") == 0 ||
      strcmp(raw, "int") == 0 || strcmp(raw, "long") == 0 || strcmp(raw, "char") == 0 ||
      strcmp(raw, "float") == 0 || strcmp(raw, "double") == 0 || strcmp(raw, "void") == 0)
    return ddup(raw);
  char *arr = ddup(raw);
  /* arrays are represented with trailing [] by caller; keep class part */
  if (strchr(raw, '.')) return ddup(raw);
  if (cls) {
    for (int i = 0; i < cls->imports.n; i++) {
      const char *imp = cls->imports.v[i];
      const char *dot = strrchr(imp, '.');
      if (dot && strcmp(dot + 1, raw) == 0) return ddup(imp);
    }
    static const char *jlang[] = {"String", "Object", "Integer", "Long", "Double", "Float",
        "Boolean", "Character", "Byte", "Short", "System", "Math", "StringBuilder",
        "Throwable", "Exception", "RuntimeException", "Error", "Class", "Enum", "Thread",
        "Iterable", "Comparable", "Override", "Deprecated", "SuppressWarnings", "CharSequence",
        "Number", "Void", "IllegalArgumentException", "IllegalStateException", "NullPointerException"};
    for (size_t i = 0; i < sizeof(jlang) / sizeof(jlang[0]); i++)
      if (strcmp(raw, jlang[i]) == 0) { char b[128]; snprintf(b, sizeof b, "java.lang.%s", raw); return ddup(b); }
    if (cls->pkg && *cls->pkg) {
      char b[512]; snprintf(b, sizeof b, "%s.%s", cls->pkg, raw); return ddup(b);
    }
  }
  (void)arr;
  return ddup(raw);
}
static char *c_desc_for_type(const char *t) {
  if (!t) return ddup("Ljava/lang/Object;");
  if (strcmp(t, "void") == 0) return ddup("V");
  if (strcmp(t, "boolean") == 0) return ddup("Z");
  if (strcmp(t, "byte") == 0) return ddup("B");
  if (strcmp(t, "short") == 0) return ddup("S");
  if (strcmp(t, "int") == 0) return ddup("I");
  if (strcmp(t, "long") == 0) return ddup("J");
  if (strcmp(t, "char") == 0) return ddup("C");
  if (strcmp(t, "float") == 0) return ddup("F");
  if (strcmp(t, "double") == 0) return ddup("D");
  size_t n = strlen(t);
  int dims = 0;
  while (n >= 2 && t[n - 2] == '[' && t[n - 1] == ']') { dims++; n -= 2; }
  char base[1024]; if (n >= sizeof base) n = sizeof base - 1;
  memcpy(base, t, n); base[n] = 0;
  char *bd;
  if (strcmp(base, "void") == 0) bd = ddup("V");
  else if (strcmp(base, "boolean") == 0) bd = ddup("Z");
  else if (strcmp(base, "byte") == 0) bd = ddup("B");
  else if (strcmp(base, "short") == 0) bd = ddup("S");
  else if (strcmp(base, "int") == 0) bd = ddup("I");
  else if (strcmp(base, "long") == 0) bd = ddup("J");
  else if (strcmp(base, "char") == 0) bd = ddup("C");
  else if (strcmp(base, "float") == 0) bd = ddup("F");
  else if (strcmp(base, "double") == 0) bd = ddup("D");
  else {
    char *in = ddup(base);
    for (char *q = in; *q; q++) if (*q == '.') *q = '/';
    size_t l = strlen(in);
    bd = (char *)GC_MALLOC(l + 3);
    bd[0] = 'L'; memcpy(bd + 1, in, l); bd[l + 1] = ';'; bd[l + 2] = 0;
  }
  char *out = (char *)GC_MALLOC((size_t)dims + strlen(bd) + 1);
  for (int i = 0; i < dims; i++) out[i] = '[';
  strcpy(out + dims, bd);
  return out;
}
static char *c_parse_type(cdeclp *p) {
  char buf[1024]; size_t n = 0;
  if (ct(p)->type != TK_IDENT) return ddup("java.lang.Object");
  const char *t = ct(p)->text;
  n = (size_t)snprintf(buf, sizeof buf, "%s", t);
  cadv(p);
  while (ctis(p, ".") && ctn(p, 1)->type == TK_IDENT) {
    cadv(p);
    if (n + 2 < sizeof buf) buf[n++] = '.';
    const char *seg = ct(p)->text;
    size_t l = strlen(seg);
    if (n + l < sizeof buf) { memcpy(buf + n, seg, l); n += l; }
    cadv(p);
  }
  if (ctis(p, "<")) c_skip_generics(p);
  while (ctis(p, "[") && ctis_n(p, 1, "]")) {
    cadv(p); cadv(p);
    if (n + 2 < sizeof buf) { buf[n++] = '['; buf[n++] = ']'; }
  }
  buf[n] = 0;
  return ddup(buf);
}
static char *c_is_type_start(cdeclp *p) {
  /* used for a simple heuristic: identifier not statement keyword */
  if (ct(p)->type != TK_IDENT) return NULL;
  const char *t = ct(p)->text;
  static const char *kw[] = {"return", "if", "else", "while", "for", "do", "switch", "case",
      "try", "catch", "finally", "throw", "new", "this", "super", "true", "false", "null",
      "break", "continue", "synchronized", "assert", "class", "interface", "enum", "record"};
  for (size_t i = 0; i < sizeof(kw) / sizeof(kw[0]); i++) if (strcmp(t, kw[i]) == 0) return NULL;
  return (char *)t;
}
static void cclass_add_field(cclass *c, cfield f) {
  if (c->nfields == c->cap_fields) {
    int cap = c->cap_fields ? c->cap_fields * 2 : 8;
    cfield *nv = (cfield *)GC_MALLOC(sizeof(cfield) * (size_t)cap);
    if (c->nfields) memcpy(nv, c->fields, sizeof(cfield) * (size_t)c->nfields);
    c->fields = nv; c->cap_fields = cap;
  }
  c->fields[c->nfields++] = f;
}
static void cclass_add_method(cclass *c, cmethod m) {
  if (c->nmethods == c->cap_methods) {
    int cap = c->cap_methods ? c->cap_methods * 2 : 8;
    cmethod *nv = (cmethod *)GC_MALLOC(sizeof(cmethod) * (size_t)cap);
    if (c->nmethods) memcpy(nv, c->methods, sizeof(cmethod) * (size_t)c->nmethods);
    c->methods = nv; c->cap_methods = cap;
  }
  c->methods[c->nmethods++] = m;
}
static char *c_method_desc(cclass *c, const char *ret, cparam *params, int np) {
  cbytes b = {0};
  char *rb = c_desc_for_type(c_resolve_type(c, ret));
  char prefix[64]; snprintf(prefix, sizeof prefix, "(%s)", rb);
  (void)prefix;
  char *out = (char *)GC_MALLOC(1024);
  size_t o = 0; out[o++] = '(';
  for (int i = 0; i < np; i++) {
    char *d = c_desc_for_type(c_resolve_type(c, params[i].type));
    size_t l = strlen(d);
    if (o + l + 8 >= 1024) break;
    memcpy(out + o, d, l); o += l;
  }
  out[o++] = ')';
  size_t l = strlen(rb);
  if (o + l + 1 >= 1024) l = 1024 - o - 1;
  memcpy(out + o, rb, l); o += l;
  out[o] = 0;
  (void)b;
  return out;
}
static void c_parse_decls(cdeclp *p, cfileunit *u, cclass *enclosing);

static void c_parse_body_or_semi(cdeclp *p, cmethod *m, const char *what) {
  (void)what;
  if (ctis(p, "{")) {
    m->body_start = p->pos;
    cskip_balanced(p, "{", "}");
    m->body_end = p->pos; /* one past closing brace */
    m->has_body = 1;
  } else {
    caccept(p, ";");
    m->has_body = 0;
  }
}

static void c_parse_class_body(cdeclp *p, cclass *c) {
  while (ct(p)->type != TK_EOF && !ctis(p, "}")) {
    if (caccept(p, ";")) continue;
    int access = 0;
    cskip_mods(p, &access);
    if (ctis(p, "class") || ctis(p, "interface") || ctis(p, "enum") || ctis(p, "record") ||
        (ctis(p, "@") && ctis_n(p, 1, "interface"))) {
      c_parse_decls(p, p->u, c);
      continue;
    }
    if (ctis(p, "{")) { cskip_balanced(p, "{", "}"); continue; }
    if (ctis(p, "}")) break;
    cclass *cls = c;
    /* constructor? Name ( */
    if (ct(p)->type == TK_IDENT && strcmp(ct(p)->text, cls->simple) == 0 && ctis_n(p, 1, "(")) {
      cmethod m; memset(&m, 0, sizeof m);
      m.name = ddup("<init>");
      m.ret = ddup("void");
      m.access = access | 0x0001;
      m.is_ctor = 1;
      m.tok_line = ct(p)->line; m.tok_col = ct(p)->col;
      m.tok_start = ct(p)->start; m.tok_end = ct(p)->end;
      cadv(p);
      caccept(p, "(");
      cparam *params = NULL; int np = 0;
      while (ct(p)->type != TK_EOF && !ctis(p, ")")) {
        cskip_annos(p); cskip_mods(p, NULL);
        char *pt = c_parse_type(p);
        caccept(p, "...");
        if (ct(p)->type != TK_IDENT) { if (ctis(p, ",")) { cadv(p); continue; } if (!ctis(p, ")")) cadv(p); continue; }
        char *pn = ddup(ct(p)->text); cadv(p);
        while (ctis(p, "[") && ctis_n(p, 1, "]")) { cadv(p); cadv(p); }
        cparam *nv = (cparam *)GC_MALLOC(sizeof(cparam) * (size_t)(np + 1));
        if (np) memcpy(nv, params, sizeof(cparam) * (size_t)np);
        nv[np].name = pn; nv[np].type = c_resolve_type(cls, pt); np++;
        params = nv;
        if (!caccept(p, ",")) break;
      }
      caccept(p, ")");
      m.params = params; m.nparams = np;
      m.desc = c_method_desc(cls, "void", params, np);
      while (ctis(p, "throws")) {
        cadv(p);
        while (ct(p)->type != TK_EOF && !ctis(p, "{") && !ctis(p, ";")) cadv(p);
      }
      c_parse_body_or_semi(p, &m, "ctor");
      cclass_add_method(cls, m);
      continue;
    }
    /* enum constant */
    if (cls->is_enum && ct(p)->type == TK_IDENT &&
        (ctis_n(p, 1, ",") || ctis_n(p, 1, ";") || ctis_n(p, 1, "(") || ctis_n(p, 1, "}") ||
         ctis_n(p, 1, "{" ))) {
      char *nm = ddup(ct(p)->text); cadv(p);
      if (ctis(p, "(")) cskip_balanced(p, "(", ")");
      if (ctis(p, "{")) cskip_balanced(p, "{", "}");
      cfield f; memset(&f, 0, sizeof f);
      f.name = nm; f.type = ddup(cls->name); f.desc = c_desc_for_type(cls->name);
      f.access = 0x0001 | 0x0008 | 0x0010 | 0x4000; f.is_static = 1; f.is_final = 1;
      f.init_start = f.init_end = -1;
      cclass_add_field(cls, f);
      if (caccept(p, ",")) continue;
      caccept(p, ";");
      continue;
    }
    /* member type (type name) */
    if (c_is_type_start(p) == NULL) {
      /* unknown token: skip one */
      cadv(p);
      continue;
    }
    char *type = c_parse_type(p);
    if (ct(p)->type != TK_IDENT) {
      /* maybe static initializer already handled above */
      while (ct(p)->type != TK_EOF && !ctis(p, ";") && !ctis(p, "}")) cadv(p);
      caccept(p, ";");
      continue;
    }
    char *name = ddup(ct(p)->text); int nline = ct(p)->line, ncol = ct(p)->col;
    int nstart = ct(p)->start, nend = ct(p)->end;
    cadv(p);
    if (ctis(p, "(")) {
      cmethod m; memset(&m, 0, sizeof m);
      m.name = name; m.ret = c_resolve_type(cls, type); m.access = access;
      m.is_static = (access & 0x0008) != 0;
      m.tok_line = nline; m.tok_col = ncol; m.tok_start = nstart; m.tok_end = nend;
      caccept(p, "(");
      cparam *params = NULL; int np = 0;
      while (ct(p)->type != TK_EOF && !ctis(p, ")")) {
        cskip_annos(p); cskip_mods(p, NULL);
        char *pt = c_parse_type(p);
        caccept(p, "...");
        if (ct(p)->type != TK_IDENT) { if (ctis(p, ",")) { cadv(p); continue; } if (!ctis(p, ")")) cadv(p); continue; }
        char *pn = ddup(ct(p)->text); cadv(p);
        while (ctis(p, "[") && ctis_n(p, 1, "]")) { cadv(p); cadv(p); }
        cparam *nv = (cparam *)GC_MALLOC(sizeof(cparam) * (size_t)(np + 1));
        if (np) memcpy(nv, params, sizeof(cparam) * (size_t)np);
        nv[np].name = pn; nv[np].type = c_resolve_type(cls, pt); np++;
        params = nv;
        if (!caccept(p, ",")) break;
      }
      caccept(p, ")");
      while (ctis(p, "[") && ctis_n(p, 1, "]")) { cadv(p); cadv(p); m.ret = ddup("[]"); }
      m.params = params; m.nparams = np;
      m.desc = c_method_desc(cls, type, params, np);
      while (ctis(p, "throws")) {
        cadv(p);
        while (ct(p)->type != TK_EOF && !ctis(p, "{") && !ctis(p, ";")) cadv(p);
      }
      c_parse_body_or_semi(p, &m, "method");
      cclass_add_method(cls, m);
      continue;
    }
    /* field(s) */
    for (;;) {
      cfield f; memset(&f, 0, sizeof f);
      f.name = name; f.type = c_resolve_type(cls, type);
      f.desc = c_desc_for_type(f.type);
      f.access = access;
      f.is_static = (access & 0x0008) != 0;
      f.is_final = (access & 0x0010) != 0;
      f.init_start = f.init_end = -1;
      while (ctis(p, "[") && ctis_n(p, 1, "]")) { cadv(p); cadv(p); f.type = "[]"; f.desc = c_desc_for_type("[]"); }
      if (caccept(p, "=")) {
        f.init_start = p->pos;
        int depth = 0;
        while (ct(p)->type != TK_EOF) {
          if (ctis(p, "(") || ctis(p, "{") || ctis(p, "[")) depth++;
          else if (ctis(p, ")") || ctis(p, "}") || ctis(p, "]")) { if (depth == 0) break; depth--; }
          if (depth == 0 && (ctis(p, ",") || ctis(p, ";"))) break;
          cadv(p);
        }
        f.init_end = p->pos;
      }
      cclass_add_field(cls, f);
      if (caccept(p, ",")) {
        if (ct(p)->type == TK_IDENT) { name = ddup(ct(p)->text); cadv(p); continue; }
      }
      break;
    }
    caccept(p, ";");
  }
}

static void c_parse_decls(cdeclp *p, cfileunit *u, cclass *enclosing) {
  int access = 0;
  cskip_mods(p, &access);
  int kind_iface = 0, kind_enum = 0;
  if (caccept(p, "class")) {}
  else if (caccept(p, "interface")) kind_iface = 1;
  else if (caccept(p, "enum")) kind_enum = 1;
  else if (caccept(p, "record")) {}
  else if (ctis(p, "@") && ctis_n(p, 1, "interface")) { cadv(p); cadv(p); kind_iface = 1; }
  else return;
  if (ct(p)->type != TK_IDENT) {
    c_emit_diag(p->dc, u->file_obj, 0, ct(p)->line, ct(p)->col, ct(p)->start, ct(p)->end,
                "compiler.err.expected", "identifier expected");
    return;
  }
  char *simple = ddup(ct(p)->text); cadv(p);
  char iname[1024];
  if (enclosing) snprintf(iname, sizeof iname, "%s$%s", enclosing->name, simple);
  else if (u->pkg && *u->pkg) {
    char pkgslash[512]; size_t k = 0;
    for (const char *q = u->pkg; *q && k + 2 < sizeof pkgslash; q++) pkgslash[k++] = *q == '.' ? '/' : *q;
    pkgslash[k] = 0;
    snprintf(iname, sizeof iname, "%s/%s", pkgslash, simple);
  } else snprintf(iname, sizeof iname, "%s", simple);
  cclass *c = (cclass *)GC_MALLOC(sizeof(cclass));
  c->name = ddup(iname);
  c->simple = simple;
  c->pkg = ddup(u->pkg ? u->pkg : "");
  c->access = access | (kind_iface ? 0x0200 : 0) | (kind_enum ? 0x4000 : 0);
  c->is_iface = kind_iface; c->is_enum = kind_enum;
  c->file_obj = u->file_obj; c->src = u->src; c->srclen = u->srclen;
  c->toks = u->toks; c->ntoks = u->ntoks;
  for (int i = 0; i < u->imports.n; i++) ds_pushc(&c->imports, u->imports.v[i]);
  if (ctis(p, "<")) c_skip_generics(p);
  if (kind_iface) c->access |= 0x0200;
  if (caccept(p, "extends")) {
    if (!c->is_iface) {
      char *t = c_parse_type(p);
      c->super_name = c_resolve_type(c, t);
    } else {
      do {
        char *t = c_parse_type(p);
        ds_pushc(&c->ifaces, t);
      } while (caccept(p, ","));
    }
  }
  if (caccept(p, "implements")) {
    do { char *t = c_parse_type(p); ds_pushc(&c->ifaces, t); } while (caccept(p, ","));
  }
  if (caccept(p, "permits")) {
    do { c_parse_type(p); } while (caccept(p, ","));
  }
  if (u->nclasses == u->cap_classes) {
    int cap = u->cap_classes ? u->cap_classes * 2 : 4;
    cclass **nv = (cclass **)GC_MALLOC(sizeof(cclass *) * (size_t)cap);
    if (u->nclasses) memcpy(nv, u->classes, sizeof(cclass *) * (size_t)u->nclasses);
    u->classes = nv; u->cap_classes = cap;
  }
  u->classes[u->nclasses++] = c;
  if (caccept(p, "{")) {
    c_parse_class_body(p, c);
    if (!caccept(p, "}") && ct(p)->type == TK_EOF) {
      c_emit_diag(p->dc, u->file_obj, 0, ct(p)->line, ct(p)->col, ct(p)->start, ct(p)->end,
                  "compiler.err.premature.eof", "reached end of file while parsing");
    }
  } else if (ct(p)->type == TK_EOF) {
    c_emit_diag(p->dc, u->file_obj, 0, ct(p)->line, ct(p)->col, ct(p)->start, ct(p)->end,
                "compiler.err.premature.eof", "reached end of file while parsing");
  }
}

static cfileunit *c_parse_unit(const char *src, size_t len, int64_t file_obj, const char *path,
                               cdiag_ctx *dc) {
  cfileunit *u = (cfileunit *)GC_MALLOC(sizeof(cfileunit));
  u->src = src; u->srclen = len; u->file_obj = file_obj; u->path = ddup(path ? path : "");
  dlex lx = {0}; doc_lex(src, len, &lx);
  u->toks = lx.v; u->ntoks = lx.n;
  cdeclp p; memset(&p, 0, sizeof p); p.u = u; p.dc = dc;
  u->pkg = ddup("");
  /* first pass package/imports and type declarations in order */
  while (ct(&p)->type != TK_EOF) {
    if (caccept(&p, ";")) continue;
    if (caccept(&p, "package")) {
      u->pkg = c_parse_name(&p, '.');
      caccept(&p, ";");
      continue;
    }
    if (caccept(&p, "import")) {
      int is_static = caccept(&p, "static");
      char *nm = c_parse_name(&p, '.');
      if (ctis(&p, ".") && ctis_n(&p, 1, "*")) { cadv(&p); cadv(&p); }
      if (nm && *nm) ds_pushc(&u->imports, nm);
      (void)is_static;
      caccept(&p, ";");
      continue;
    }
    if (ctis(&p, "class") || ctis(&p, "interface") || ctis(&p, "enum") || ctis(&p, "record") ||
        ctis(&p, "@") || ctis(&p, "public") || ctis(&p, "final") || ctis(&p, "abstract") ||
        ct(&p)->type == TK_IDENT) {
      int before = p.pos;
      c_parse_decls(&p, u, NULL);
      if (p.pos == before) cadv(&p);
      continue;
    }
    cadv(&p);
  }
  return u;
}

/* Bytecode compiler for the in-process fallback. */
typedef struct clocal { char *name; char *type; int slot; } clocal;
typedef struct cpatch { int off, label; } cpatch;
typedef struct compl {
  cbytes code;
  int max_stack, max_locals, next_slot;
  int labels[256], nlabels;
  cpatch patches[1024];
  int npatch;
  clocal locals[256];
  int nlocals;
  cclass *cls;
  cunit *unused;
  cfileunit *unit;
  cpool cp;
  cdiag_ctx *dc;
  cmethod *cur;
  int pos, end;
  dtok *toks;
  int ntoks;
  int unsupported;
  int emit;
} compl;

static dtok *ctk(compl *c) { return &c->toks[c->pos]; }
static dtok *ctkn(compl *c, int n) {
  int i = c->pos + n;
  if (i >= c->ntoks) i = c->ntoks - 1;
  return &c->toks[i];
}
static int ctk_is(compl *c, const char *s) { return strcmp(ctk(c)->text, s) == 0; }
static int ctk_isn(compl *c, int n, const char *s) { return strcmp(ctkn(c, n)->text, s) == 0; }
static int ctk_ident(compl *c) { return ctk(c)->type == TK_IDENT; }
static dtok *ctk_adv(compl *c) {
  dtok *t = ctk(c);
  if (c->pos < c->ntoks - 1) c->pos++;
  return t;
}
static int ctk_accept(compl *c, const char *s) { if (ctk_is(c, s)) { ctk_adv(c); return 1; } return 0; }

static void cb_op(compl *c, int op) { if (c->emit) cb_u1(&c->code, op); }
static void cb_op_u1(compl *c, int op, int v) { if (c->emit) { cb_u1(&c->code, op); cb_u1(&c->code, v); } }
static void cb_op_u2(compl *c, int op, int v) { if (c->emit) { cb_u1(&c->code, op); cb_u2(&c->code, v); } }
static int c_new_label(compl *c) {
  if (c->nlabels >= 256) return 0;
  int l = c->nlabels++;
  c->labels[l] = -1;
  return l;
}
static void c_set_label(compl *c, int l) {
  if (l < 0 || l >= c->nlabels) return;
  if (!c->emit) return;
  c->labels[l] = c->code.n;
  for (int i = 0; i < c->npatch; i++) {
    if (c->patches[i].label != l) continue;
    int at = c->patches[i].off;
    if (at + 2 <= c->code.n) {
      int delta = c->labels[l] - at;
      c->code.p[at] = (uint8_t)((delta >> 8) & 0xff);
      c->code.p[at + 1] = (uint8_t)(delta & 0xff);
    }
  }
}
static void cb_branch(compl *c, int op, int label) {
  if (!c->emit) return;
  cb_u1(&c->code, op);
  int off = c->code.n;
  cb_u2(&c->code, 0);
  if (c->npatch < 1024) {
    c->patches[c->npatch].off = off;
    c->patches[c->npatch].label = label;
    c->npatch++;
  }
}
static void cb_ldc_idx(compl *c, int idx, int wide) {
  if (!c->emit) return;
  if (wide) { cb_u1(&c->code, 0x13); cb_u2(&c->code, idx); }
  else { cb_u1(&c->code, 0x12); cb_u1(&c->code, idx); }
}
static void cb_ldc_any(compl *c, int idx) {
  if (!c->emit) return;
  if (idx <= 255) { cb_u1(&c->code, 0x12); cb_u1(&c->code, idx); }
  else { cb_u1(&c->code, 0x13); cb_u2(&c->code, idx); }
}

static char *ct_internal(const char *t) {
  if (!t) return ddup("java/lang/Object");
  if (strcmp(t, "boolean") == 0 || strcmp(t, "byte") == 0 || strcmp(t, "short") == 0 ||
      strcmp(t, "int") == 0 || strcmp(t, "long") == 0 || strcmp(t, "char") == 0 ||
      strcmp(t, "float") == 0 || strcmp(t, "double") == 0 || strcmp(t, "void") == 0)
    return ddup(t);
  size_t n = strlen(t), dims = 0;
  while (n >= 2 && t[n - 2] == '[' && t[n - 1] == ']') { dims++; n -= 2; }
  char base[1024]; if (n >= sizeof base) n = sizeof base - 1;
  memcpy(base, t, n); base[n] = 0;
  char *out = (char *)GC_MALLOC(n + dims * 2 + 8);
  size_t o = 0;
  for (size_t i = 0; i < dims; i++) out[o++] = '[';
  if (dims) out[o++] = 'L';
  for (size_t i = 0; i < n; i++) out[o++] = base[i] == '.' ? '/' : base[i];
  if (dims) out[o++] = ';';
  out[o] = 0;
  return out;
}
static int c_is_prim(const char *t) {
  return t && (strcmp(t, "boolean") == 0 || strcmp(t, "byte") == 0 || strcmp(t, "short") == 0 ||
               strcmp(t, "int") == 0 || strcmp(t, "long") == 0 || strcmp(t, "char") == 0 ||
               strcmp(t, "float") == 0 || strcmp(t, "double") == 0 || strcmp(t, "void") == 0);
}
static int c_wide(const char *t) { return t && (strcmp(t, "long") == 0 || strcmp(t, "double") == 0); }
static int c_slot_size(const char *t) { return c_wide(t) ? 2 : 1; }

static void c_emit_load(compl *c, const char *type, int slot) {
  if (!c->emit) return;
  if (!type || !c_is_prim(type)) { cb_u1(&c->code, 0x19); cb_u1(&c->code, slot); }
  else if (strcmp(type, "long") == 0) { cb_u1(&c->code, 0x16); cb_u1(&c->code, slot); }
  else if (strcmp(type, "float") == 0) { cb_u1(&c->code, 0x17); cb_u1(&c->code, slot); }
  else if (strcmp(type, "double") == 0) { cb_u1(&c->code, 0x18); cb_u1(&c->code, slot); }
  else { cb_u1(&c->code, 0x15); cb_u1(&c->code, slot); }
}
static void c_emit_store(compl *c, const char *type, int slot) {
  if (!c->emit) return;
  if (!type || !c_is_prim(type)) { cb_u1(&c->code, 0x3a); cb_u1(&c->code, slot); }
  else if (strcmp(type, "long") == 0) { cb_u1(&c->code, 0x37); cb_u1(&c->code, slot); }
  else if (strcmp(type, "float") == 0) { cb_u1(&c->code, 0x38); cb_u1(&c->code, slot); }
  else if (strcmp(type, "double") == 0) { cb_u1(&c->code, 0x39); cb_u1(&c->code, slot); }
  else { cb_u1(&c->code, 0x36); cb_u1(&c->code, slot); }
}
static void c_emit_default(compl *c, const char *type) {
  if (!type || strcmp(type, "void") == 0) return;
  if (!c_is_prim(type)) { cb_op(c, 0x01); return; }
  if (strcmp(type, "long") == 0) { cb_op(c, 0x09); return; }
  if (strcmp(type, "float") == 0) { cb_op(c, 0x0b); return; }
  if (strcmp(type, "double") == 0) { cb_op(c, 0x0e); return; }
  cb_op(c, 0x03);
}
static void c_emit_pop(compl *c, const char *type) {
  if (!type || strcmp(type, "void") == 0) return;
  cb_op(c, c_wide(type) ? 0x58 : 0x57);
}
static clocal *c_local_find(compl *c, const char *name) {
  for (int i = c->nlocals - 1; i >= 0; i--)
    if (strcmp(c->locals[i].name, name) == 0) return &c->locals[i];
  return NULL;
}
static clocal *c_local_add(compl *c, const char *name, const char *type) {
  if (c->nlocals >= 256) return NULL;
  clocal *l = &c->locals[c->nlocals++];
  l->name = ddup(name); l->type = ddup(type); l->slot = c->next_slot;
  c->next_slot += c_slot_size(type);
  return l;
}
static cfield *c_field_find(cclass *cls, const char *name) {
  if (!cls) return NULL;
  for (int i = 0; i < cls->nfields; i++)
    if (strcmp(cls->fields[i].name, name) == 0) return &cls->fields[i];
  return NULL;
}
static cmethod *c_method_find(cclass *cls, const char *name, int nargs) {
  if (!cls) return NULL;
  for (int i = 0; i < cls->nmethods; i++) {
    cmethod *m = &cls->methods[i];
    if (strcmp(m->name, name) == 0 && m->nparams == nargs) return m;
  }
  for (int i = 0; i < cls->nmethods; i++) {
    cmethod *m = &cls->methods[i];
    if (strcmp(m->name, name) == 0) return m;
  }
  return NULL;
}
static void c_emit_ldc_string(compl *c, const char *s) {
  int idx = cp_string(&c->cp, s);
  cb_ldc_any(c, idx);
}
static int64_t c_parse_long_literal(const char *s) {
  int base = 10;
  if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) base = 16;
  return strtoll(s, NULL, base);
}
static char *c_unescape(const char *tok, size_t *outlen) {
  size_t n = strlen(tok);
  char *out = (char *)GC_MALLOC(n + 1);
  size_t o = 0;
  const char *p = tok;
  if (*p == '"' || *p == '\'') p++;
  size_t end = n;
  if (end > 0 && (tok[end - 1] == '"' || tok[end - 1] == '\'')) end--;
  while ((size_t)(p - tok) < end) {
    char ch = *p++;
    if (ch != '\\') { out[o++] = ch; continue; }
    if ((size_t)(p - tok) >= end) break;
    char e = *p++;
    switch (e) {
      case 'n': out[o++] = '\n'; break;
      case 'r': out[o++] = '\r'; break;
      case 't': out[o++] = '\t'; break;
      case 'b': out[o++] = '\b'; break;
      case 'f': out[o++] = '\f'; break;
      case '\\': out[o++] = '\\'; break;
      case '"': out[o++] = '"'; break;
      case '\'': out[o++] = '\''; break;
      case '0': out[o++] = 0; break;
      default: out[o++] = e; break;
    }
  }
  out[o] = 0;
  if (outlen) *outlen = o;
  return out;
}

static char *c_parse_expr(compl *c);
static char *c_parse_primary(compl *c);
static char *c_parse_type_like(compl *c);

static void c_emit_arg_convert(compl *c, const char *from, const char *to) {
  if (!c->emit || !from || !to) return;
  if (strcmp(from, to) == 0) return;
  if (strcmp(to, "double") == 0 && strcmp(from, "int") == 0) cb_op(c, 0x87);
  else if (strcmp(to, "long") == 0 && strcmp(from, "int") == 0) cb_op(c, 0x85);
  else if (strcmp(to, "float") == 0 && strcmp(from, "int") == 0) cb_op(c, 0x86);
}

static int c_param_type_ok(const char *from, const char *to) {
  if (!from || !to) return 1;
  if (strcmp(from, to) == 0) return 1;
  if (strcmp(to, "java.lang.Object") == 0 && !c_is_prim(from)) return 1;
  if (c_is_prim(from) && c_is_prim(to)) return 1;
  if (strcmp(to, "java.lang.String") == 0 && strcmp(from, "null") == 0) return 1;
  if (strcmp(to, "null") == 0 && !c_is_prim(from)) return 1;
  return 0;
}

static void c_error_at(compl *c, dtok *t, const char *code, const char *msg) {
  if (!c->dc) return;
  c_emit_diag(c->dc, c->cls ? c->cls->file_obj : 0, 0, t->line, t->col, t->start, t->end, code, msg);
}
static void c_error_span(compl *c, dtok *t, dtok *endt, const char *code, const char *msg) {
  if (!c->dc) return;
  int e = endt && endt->end > t->start ? endt->end : t->start + 1;
  c_emit_diag(c->dc, c->cls ? c->cls->file_obj : 0, 0, t->line, t->col, t->start, e, code, msg);
}

static const char *c_known_jdk_method(const char *owner, const char *name, int nargs,
                                      const char **desc_out, const char **ret_out, int *is_static) {
  *is_static = 1;
  char owner_buf[512];
  snprintf(owner_buf, sizeof owner_buf, "%s", owner ? owner : "");
  for (char *q = owner_buf; *q; q++) if (*q == '/') *q = '.';
  owner = owner_buf;
  if (strcmp(owner, "java.io.PrintStream") == 0 || strcmp(owner, "java.io.PrintWriter") == 0) {
    *is_static = 0;
    if (strcmp(name, "println") == 0 || strcmp(name, "print") == 0) {
      const char *d = nargs == 0 ? "()V" : "(Ljava/lang/String;)V";
      if (nargs == 1) d = "(Ljava/lang/String;)V";
      *desc_out = d; *ret_out = "void"; return "void";
    }
    if (strcmp(name, "printf") == 0) { *desc_out = "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;"; *ret_out = owner; return owner; }
    if (strcmp(name, "flush") == 0 || strcmp(name, "close") == 0) { *desc_out = "()V"; *ret_out = "void"; return "void"; }
  }
  if (strcmp(owner, "java.lang.System") == 0) {
    if (strcmp(name, "currentTimeMillis") == 0) { *desc_out = "()J"; *ret_out = "long"; return "long"; }
    if (strcmp(name, "nanoTime") == 0) { *desc_out = "()J"; *ret_out = "long"; return "long"; }
    if (strcmp(name, "exit") == 0) { *desc_out = "(I)V"; *ret_out = "void"; return "void"; }
    if (strcmp(name, "arraycopy") == 0) { *desc_out = "(Ljava/lang/Object;ILjava/lang/Object;II)V"; *ret_out = "void"; return "void"; }
  }
  if (strcmp(owner, "java.lang.Math") == 0) {
    if (strcmp(name, "abs") == 0) { *desc_out = "(I)I"; *ret_out = "int"; return "int"; }
    if (strcmp(name, "max") == 0 || strcmp(name, "min") == 0) { *desc_out = "(II)I"; *ret_out = "int"; return "int"; }
    if (strcmp(name, "sqrt") == 0 || strcmp(name, "pow") == 0) { *desc_out = "(D)D"; *ret_out = "double"; return "double"; }
  }
  if (strcmp(owner, "java.lang.Integer") == 0) {
    if (strcmp(name, "parseInt") == 0) { *desc_out = "(Ljava/lang/String;)I"; *ret_out = "int"; return "int"; }
    if (strcmp(name, "valueOf") == 0) { *desc_out = "(I)Ljava/lang/Integer;"; *ret_out = "java.lang.Integer"; return "java.lang.Integer"; }
    if (strcmp(name, "toString") == 0) { *desc_out = "(I)Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
  }
  if (strcmp(owner, "java.lang.Long") == 0) {
    if (strcmp(name, "parseLong") == 0) { *desc_out = "(Ljava/lang/String;)J"; *ret_out = "long"; return "long"; }
  }
  if (strcmp(owner, "java.lang.String") == 0) {
    *is_static = 0;
    if (strcmp(name, "length") == 0) { *desc_out = "()I"; *ret_out = "int"; return "int"; }
    if (strcmp(name, "charAt") == 0) { *desc_out = "(I)C"; *ret_out = "char"; return "char"; }
    if (strcmp(name, "substring") == 0) { *desc_out = "(I)Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
    if (strcmp(name, "concat") == 0) { *desc_out = "(Ljava/lang/String;)Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
    if (strcmp(name, "toString") == 0 || strcmp(name, "trim") == 0 ||
        strcmp(name, "toLowerCase") == 0 || strcmp(name, "toUpperCase") == 0 ||
        strcmp(name, "intern") == 0) { *desc_out = "()Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
    if (strcmp(name, "equals") == 0) { *desc_out = "(Ljava/lang/Object;)Z"; *ret_out = "boolean"; return "boolean"; }
    if (strcmp(name, "isEmpty") == 0 || strcmp(name, "startsWith") == 0 || strcmp(name, "endsWith") == 0 || strcmp(name, "contains") == 0) {
      *desc_out = strcmp(name, "isEmpty") == 0 ? "()Z" : "(Ljava/lang/String;)Z"; *ret_out = "boolean"; return "boolean";
    }
    if (strcmp(name, "valueOf") == 0) {
      *is_static = 1; *desc_out = nargs == 1 ? "(I)Ljava/lang/String;" : "()Ljava/lang/String;";
      if (nargs == 1) { *ret_out = "java.lang.String"; return "java.lang.String"; }
    }
  }
  if (strcmp(owner, "java.lang.StringBuilder") == 0 || strcmp(owner, "java.lang.StringBuffer") == 0) {
    *is_static = 0;
    if (strcmp(name, "append") == 0) {
      const char *d = "(Ljava/lang/String;)Ljava/lang/StringBuilder;";
      if (nargs == 1) {
        if (strcmp(name, "append") == 0) d = "(Ljava/lang/String;)Ljava/lang/StringBuilder;";
      }
      *desc_out = d; *ret_out = "java.lang.StringBuilder"; return "java.lang.StringBuilder";
    }
    if (strcmp(name, "toString") == 0) { *desc_out = "()Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
    if (strcmp(name, "length") == 0) { *desc_out = "()I"; *ret_out = "int"; return "int"; }
  }
  if (strcmp(owner, "java.lang.Object") == 0) {
    *is_static = 0;
    if (strcmp(name, "toString") == 0) { *desc_out = "()Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
    if (strcmp(name, "equals") == 0) { *desc_out = "(Ljava/lang/Object;)Z"; *ret_out = "boolean"; return "boolean"; }
    if (strcmp(name, "hashCode") == 0) { *desc_out = "()I"; *ret_out = "int"; return "int"; }
    if (strcmp(name, "getClass") == 0) { *desc_out = "()Ljava/lang/Class;"; *ret_out = "java.lang.Class"; return "java.lang.Class"; }
  }
  if (strcmp(owner, "java.lang.Class") == 0) {
    *is_static = 0;
    if (strcmp(name, "getName") == 0 || strcmp(name, "getSimpleName") == 0) { *desc_out = "()Ljava/lang/String;"; *ret_out = "java.lang.String"; return "java.lang.String"; }
  }
  if (strcmp(owner, "java.lang.Thread") == 0) {
    if (strcmp(name, "sleep") == 0) { *is_static = 1; *desc_out = "(J)V"; *ret_out = "void"; return "void"; }
  }
  return NULL;
}

static char *c_parse_args(compl *c, int *nargs_out, char **types_out, int max_types) {
  int n = 0;
  if (ctk_accept(c, "(")) {
    while (!ctk_is(c, ")") && ctk(c)->type != TK_EOF) {
      char *t = c_parse_expr(c);
      if (n < max_types) types_out[n] = t;
      n++;
      if (!ctk_accept(c, ",")) break;
    }
    ctk_accept(c, ")");
  }
  *nargs_out = n;
  return ddup("void");
}

static char *c_parse_method_call(compl *c, const char *owner_internal, int is_static_call,
                                 int has_receiver_emitted, const char *receiver_type,
                                 const char *name) {
  int argn = 0;
  char *argtypes[32];
  memset(argtypes, 0, sizeof argtypes);
  /* parse args first (they emit on stack) */
  ctk_accept(c, "(");
  while (!ctk_is(c, ")") && ctk(c)->type != TK_EOF) {
    char *at = c_parse_expr(c);
    if (argn < 32) argtypes[argn] = at;
    argn++;
    if (!ctk_accept(c, ",")) break;
  }
  ctk_accept(c, ")");
  /* check same-class method */
  cmethod *own = NULL;
  int owner_is_self = 0;
  if (c->cls && (strcmp(owner_internal, c->cls->name) == 0 ||
                 strcmp(owner_internal, c->cls->simple) == 0)) {
    own = c_method_find(c->cls, name, argn);
    owner_is_self = 1;
    if (!is_static_call && !has_receiver_emitted) {
      /* receiver this not emitted yet: but args already emitted; cannot insert */
      /* handled by caller for unqualified calls */
    }
  }
  if (owner_is_self && own) {
    const char *ret = own->ret ? own->ret : "void";
    if (own->is_static) {
      cb_op_u2(c, 0xb8, cp_method(&c->cp, c->cls->name, own->name, own->desc));
    } else {
      if (!has_receiver_emitted) {
        /* cannot fix stack ordering; emit a warning-style no-op return */
        c->unsupported = 1;
        return ddup(ret);
      }
      cb_op_u2(c, 0xb6, cp_method(&c->cp, c->cls->name, own->name, own->desc));
    }
    return ddup(ret);
  }
  const char *desc = NULL, *ret = NULL;
  int jstatic = 0;
  const char *kt = c_known_jdk_method(owner_internal, name, argn, &desc, &ret, &jstatic);
  if (kt && desc && ret) {
    if (jstatic && !is_static_call) {
      /* owner known static like Math; if called via class pseudo is_static_call true */
    }
    if (is_static_call || jstatic) {
      /* String.valueOf/Integer.toString etc are static; instance String methods handled below */
      if (jstatic) {
        /* If receiver was emitted because it was a class pseudo, no value is on stack (good) */
        cb_op_u2(c, 0xb8, cp_method(&c->cp, owner_internal, name, desc));
      } else {
        cb_op_u2(c, 0xb6, cp_method(&c->cp, owner_internal, name, desc));
      }
    } else {
      cb_op_u2(c, 0xb6, cp_method(&c->cp, owner_internal, name, desc));
    }
    return ddup(ret);
  }
  /* fallback: guess descriptor from emitted arg types and treat as virtual/Object */
  char descbuf[512]; size_t o = 0; descbuf[o++] = '(';
  for (int i = 0; i < argn && i < 32; i++) {
    char *d = c_desc_for_type(argtypes[i] ? argtypes[i] : "java.lang.Object");
    size_t l = strlen(d);
    if (o + l + 8 < sizeof descbuf) { memcpy(descbuf + o, d, l); o += l; }
  }
  descbuf[o++] = ')';
  descbuf[o++] = 'L'; descbuf[o++] = 'j'; descbuf[o++] = 'a'; descbuf[o++] = 'v'; descbuf[o++] = 'a';
  descbuf[o++] = '/'; descbuf[o++] = 'l'; descbuf[o++] = 'a'; descbuf[o++] = 'n'; descbuf[o++] = 'g';
  descbuf[o++] = '/'; descbuf[o++] = 'O'; descbuf[o++] = 'b'; descbuf[o++] = 'j'; descbuf[o++] = 'e';
  descbuf[o++] = 'c'; descbuf[o++] = 't'; descbuf[o++] = ';'; descbuf[o] = 0;
  if (!owner_internal || !*owner_internal) owner_internal = receiver_type ? ct_internal(receiver_type) : "java/lang/Object";
  if (is_static_call) cb_op_u2(c, 0xb8, cp_method(&c->cp, owner_internal, name, descbuf));
  else cb_op_u2(c, 0xb6, cp_method(&c->cp, owner_internal, name, descbuf));
  return ddup("java.lang.Object");
}

static char *c_parse_primary(compl *c) {
  dtok *t = ctk(c);
  if (t->type == TK_NUM) {
    ctk_adv(c);
    const char *s = t->text;
    size_t len = strlen(s);
    int is_float = strchr(s, '.') != NULL || (strchr(s, 'e') || strchr(s, 'E'));
    int is_long = len > 0 && (s[len - 1] == 'L' || s[len - 1] == 'l');
    int is_f = len > 0 && (s[len - 1] == 'F' || s[len - 1] == 'f');
    int is_d = len > 0 && (s[len - 1] == 'D' || s[len - 1] == 'd');
    if (is_long) {
      int64_t v = c_parse_long_literal(s);
      cb_ldc_idx(c, cp_long(&c->cp, v), 1);
      return ddup("long");
    }
    if (is_float || is_f) {
      float f = (float)atof(s);
      int64_t bits = 0; memcpy(&bits, &f, sizeof f);
      cb_ldc_idx(c, cp_float(&c->cp, bits & 0xffffffffLL), 0);
      return ddup("float");
    }
    if (is_float || is_d) {
      double d = atof(s);
      int64_t bits = 0; memcpy(&bits, &d, sizeof d);
      cb_ldc_idx(c, cp_double(&c->cp, bits), 1);
      return ddup("double");
    }
    int64_t v = c_parse_long_literal(s);
    if (v >= 0 && v <= 5) cb_op(c, 0x03 + (int)v);
    else if (v == -1) cb_op(c, 0x02);
    else if (v >= -128 && v <= 127) cb_op_u1(c, 0x10, (int)v & 0xff);
    else if (v >= -32768 && v <= 32767) cb_op_u2(c, 0x11, (int)v & 0xffff);
    else cb_ldc_any(c, cp_int(&c->cp, v));
    return ddup("int");
  }
  if (t->type == TK_STRING) {
    ctk_adv(c);
    char *s = c_unescape(t->text, NULL);
    c_emit_ldc_string(c, s);
    return ddup("java.lang.String");
  }
  if (t->type == TK_CHAR) {
    ctk_adv(c);
    char *s = c_unescape(t->text, NULL);
    int v = s && s[0] ? (unsigned char)s[0] : 0;
    cb_op_u1(c, 0x10, v & 0xff);
    return ddup("char");
  }
  if (ctk_is(c, "(")) {
    ctk_adv(c);
    char *ty = c_parse_expr(c);
    ctk_accept(c, ")");
    return ty;
  }
  if (ctk_is(c, "new")) {
    ctk_adv(c);
    char *raw = c_parse_type_like(c);
    char *rt = c_resolve_type(c->cls, raw);
    if (ctk_is(c, "[")) {
      ctk_adv(c);
      char *sz = c_parse_expr(c);
      (void)sz;
      ctk_accept(c, "]");
      char *at = (char *)GC_MALLOC(strlen(rt) + 3);
      snprintf(at, strlen(rt) + 3, "%s[]", rt);
      int op = 0xbd;
      if (strcmp(rt, "int") == 0) op = 0xbc; else if (strcmp(rt, "char") == 0) op = 0xbc;
      if (op == 0xbc) {
        int code = strcmp(rt, "int") == 0 ? 10 : 5;
        cb_op_u1(c, 0xbc, code);
      } else cb_op_u2(c, 0xbd, cp_class(&c->cp, ct_internal(rt)));
      return at;
    }
    int argn = 0; char *argtypes[32]; memset(argtypes, 0, sizeof argtypes);
    if (ctk_accept(c, "(")) {
      while (!ctk_is(c, ")") && ctk(c)->type != TK_EOF) {
        char *at = c_parse_expr(c);
        if (argn < 32) argtypes[argn] = at;
        argn++;
        if (!ctk_accept(c, ",")) break;
      }
      ctk_accept(c, ")");
    }
    const char *owner = ct_internal(rt);
    const char *desc = argn == 0 ? "()V" : NULL;
    if (!desc) {
      cbytes db = {0}; (void)db;
      char tmp[256]; size_t o = 0; tmp[o++] = '(';
      for (int i = 0; i < argn && i < 32; i++) {
        char *d = c_desc_for_type(argtypes[i] ? argtypes[i] : "java.lang.Object");
        size_t l = strlen(d);
        if (o + l + 4 < sizeof tmp) { memcpy(tmp + o, d, l); o += l; }
      }
      tmp[o++] = ')'; tmp[o++] = 'V'; tmp[o] = 0;
      desc = ddup(tmp);
    }
    cb_op_u2(c, 0xbb, cp_class(&c->cp, owner));
    cb_op(c, 0x59);
    cb_op_u2(c, 0xb7, cp_method(&c->cp, owner, "<init>", desc));
    return rt;
  }
  if (t->type == TK_IDENT) {
    char *name = ddup(t->text);
    if (strcmp(name, "true") == 0) { ctk_adv(c); cb_op(c, 0x04); return ddup("boolean"); }
    if (strcmp(name, "false") == 0) { ctk_adv(c); cb_op(c, 0x03); return ddup("boolean"); }
    if (strcmp(name, "null") == 0) { ctk_adv(c); cb_op(c, 0x01); return ddup("null"); }
    if (strcmp(name, "this") == 0) {
      ctk_adv(c);
      c_emit_load(c, "ref", 0);
      return ddup(c->cls ? c->cls->name : "java.lang.Object");
    }
    if (strcmp(name, "super") == 0) { ctk_adv(c); c_emit_load(c, "ref", 0); return ddup("java.lang.Object"); }
    clocal *l = c_local_find(c, name);
    if (l) {
      ctk_adv(c);
      c_emit_load(c, l->type, l->slot);
      return ddup(l->type);
    }
    cfield *f = c_field_find(c->cls, name);
    if (f && !ctk_isn(c, 1, "(")) {
      ctk_adv(c);
      const char *owner = c->cls ? c->cls->name : "java/lang/Object";
      if (f->is_static) cb_op_u2(c, 0xb2, cp_field(&c->cp, owner, f->name, f->desc));
      else {
        c_emit_load(c, "ref", 0);
        cb_op_u2(c, 0xb4, cp_field(&c->cp, owner, f->name, f->desc));
      }
      return ddup(f->type);
    }
    /* unqualified method call */
    if (ctk_isn(c, 1, "(")) {
      if (c->cls) {
        /* Determine static to avoid receiver ordering; if instance emit aload_0 before args */
        cmethod *m = c_method_find(c->cls, name, 0);
        /* count args by scanning tokens */
        int depth = 1, nargs = 0, i = c->pos + 2;
        while (i < c->ntoks && depth > 0) {
          if (strcmp(c->toks[i].text, "(") == 0 || strcmp(c->toks[i].text, "[") == 0) depth++;
          else if (strcmp(c->toks[i].text, ")") == 0 || strcmp(c->toks[i].text, "]") == 0) depth--;
          else if (depth == 1 && strcmp(c->toks[i].text, ",") == 0) nargs++;
          i++;
        }
        if (depth <= 0 && i > c->pos + 2) nargs++;
        else nargs = 0;
        m = c_method_find(c->cls, name, nargs);
        ctk_adv(c); /* name */
        if (m && !m->is_static) c_emit_load(c, "ref", 0);
        int emitted = m && !m->is_static;
        char *ret = c_parse_method_call(c, c->cls->name, m ? m->is_static : 1, emitted,
                                        c->cls->name, name);
        return ret;
      }
    }
    /* class pseudo value */
    ctk_adv(c);
    char *resolved = c_resolve_type(c->cls, name);
    /* mark class-ness through return type and caller postfix checks known classes */
    return resolved;
  }
  /* illegal start of expression */
  c_error_at(c, t, "compiler.err.illegal.start.of.expr", "illegal start of expression");
  if (ctk_is(c, ";") || ctk_is(c, "}") || ctk_is(c, ")") || t->type == TK_EOF) {
    if (t->type != TK_EOF) ctk_adv(c);
  } else ctk_adv(c);
  cb_op(c, 0x03); /* recover with zero */
  return ddup("int");
}

static char *c_parse_type_like(compl *c) {
  char buf[1024]; size_t n = 0;
  if (ctk(c)->type != TK_IDENT) return ddup("java.lang.Object");
  const char *s = ctk(c)->text;
  n = (size_t)snprintf(buf, sizeof buf, "%s", s);
  ctk_adv(c);
  while (ctk_is(c, ".") && ctkn(c, 1)->type == TK_IDENT) {
    ctk_adv(c);
    if (n + 2 < sizeof buf) buf[n++] = '.';
    const char *seg = ctk(c)->text; size_t l = strlen(seg);
    if (n + l < sizeof buf) { memcpy(buf + n, seg, l); n += l; }
    ctk_adv(c);
  }
  if (ctk_is(c, "<")) {
    int depth = 0;
    while (ctk(c)->type != TK_EOF) {
      if (ctk_is(c, "<")) depth++;
      else if (ctk_is(c, ">")) { ctk_adv(c); if (--depth <= 0) break; continue; }
      else if (ctk_is(c, ">>")) { ctk_adv(c); depth -= 2; if (depth <= 0) break; continue; }
      ctk_adv(c);
    }
  }
  buf[n] = 0;
  return ddup(buf);
}

static char *c_parse_postfix(compl *c) {
  dtok *first_tok = ctk(c);
  int start_pos = c->pos;
  char *type = c_parse_primary(c);
  int emitted = 1;
  if (c->pos == start_pos + 1 && first_tok->type == TK_IDENT &&
      !c_local_find(c, first_tok->text) && !c_field_find(c->cls, first_tok->text)) {
    /* may be a class pseudo value; no bytecode was emitted */
    emitted = 0;
  }
  if (first_tok->type == TK_IDENT && (strcmp(first_tok->text, "true") == 0 ||
      strcmp(first_tok->text, "false") == 0 || strcmp(first_tok->text, "null") == 0 ||
      strcmp(first_tok->text, "this") == 0 || strcmp(first_tok->text, "super") == 0))
    emitted = 1;
  if (ctk_is(c, "(") && type) {
    /* call on a class pseudo value produced by identifier */
    char *ret = c_parse_method_call(c, ct_internal(type), 0, emitted, type, "");
    return ret;
  }
  while (ctk(c)->type != TK_EOF) {
    if (ctk_is(c, ".")) {
      ctk_adv(c);
      if (ctk(c)->type != TK_IDENT) break;
      char *mem = ddup(ctk(c)->text);
      dtok *memtok = ctk(c);
      ctk_adv(c);
      if (ctk_is(c, "(")) {
        int is_static_call = 0;
        int class_member = !emitted;
        if (class_member) {
          /* class pseudo receiver like System/Math/own class */
          const char *internal = ct_internal(type);
          if (c->cls && (strcmp(internal, c->cls->name) == 0 ||
                         strcmp(type, c->cls->simple) == 0)) internal = c->cls->name;
          if (strcmp(internal, "java.lang.Math") == 0 || strcmp(internal, "java.lang.Integer") == 0 ||
              strcmp(internal, "java.lang.String") == 0 || strcmp(internal, "java.lang.System") == 0 ||
              strcmp(internal, "java.lang.Thread") == 0 || strcmp(internal, "java.lang.Class") == 0)
            is_static_call = 1;
          char *ret = c_parse_method_call(c, internal, is_static_call, emitted, type, mem);
          type = ret; emitted = 1;
          continue;
        }
        char *owner = ct_internal(type);
        char *ret = c_parse_method_call(c, owner, 0, emitted, type, mem);
        type = ret; emitted = 1;
        continue;
      }
      if (!emitted) {
        /* static field on class pseudo */
        const char *owner = ct_internal(type);
        if ((strcmp(owner, "java.lang.System") == 0 || strcmp(owner, "java/lang/System") == 0) && strcmp(mem, "out") == 0) {
          cb_op_u2(c, 0xb2, cp_field(&c->cp, "java/lang/System", "out", "Ljava/io/PrintStream;"));
          type = ddup("java.io.PrintStream"); emitted = 1; continue;
        }
        if ((strcmp(owner, "java.lang.System") == 0 || strcmp(owner, "java/lang/System") == 0) && strcmp(mem, "err") == 0) {
          cb_op_u2(c, 0xb2, cp_field(&c->cp, "java/lang/System", "err", "Ljava/io/PrintStream;"));
          type = ddup("java.io.PrintStream"); emitted = 1; continue;
        }
        if (c->cls && strcmp(owner, c->cls->name) == 0) {
          cfield *f = c_field_find(c->cls, mem);
          if (f) {
            cb_op_u2(c, 0xb2, cp_field(&c->cp, c->cls->name, f->name, f->desc));
            type = ddup(f->type); emitted = 1; continue;
          }
        }
        c_error_at(c, memtok, "compiler.err.cant.resolve.location", "cannot find symbol");
        cb_op(c, 0x01);
        type = ddup("java.lang.Object"); emitted = 1; continue;
      }
      /* instance field */
      const char *owner = ct_internal(type);
      if (c->cls && strcmp(owner, c->cls->name) == 0) {
        cfield *f = c_field_find(c->cls, mem);
        if (f) {
          cb_op_u2(c, 0xb4, cp_field(&c->cp, c->cls->name, f->name, f->desc));
          type = ddup(f->type); continue;
        }
      }
      if (strcmp(mem, "length") == 0) {
        cb_op(c, 0xbe);
        type = ddup("int"); continue;
      }
      c_error_at(c, memtok, "compiler.err.cant.resolve.location", "cannot find symbol");
      type = ddup("java.lang.Object");
      continue;
    }
    if (ctk_is(c, "[")) {
      ctk_adv(c);
      c_parse_expr(c);
      ctk_accept(c, "]");
      size_t n = strlen(type);
      if (n >= 2 && type[n - 2] == '[' && type[n - 1] == ']') {
        type = ddup(type);
        type[n - 2] = 0;
      } else type = ddup("java.lang.Object");
      int op = 0x32;
      if (strcmp(type, "int") == 0) op = 0x2e; else if (strcmp(type, "boolean") == 0 || strcmp(type, "byte") == 0) op = 0x33;
      else if (strcmp(type, "char") == 0) op = 0x34; else if (strcmp(type, "long") == 0) op = 0x2f;
      else if (strcmp(type, "double") == 0) op = 0x31; else if (strcmp(type, "float") == 0) op = 0x30;
      cb_op(c, op);
      continue;
    }
    if (ctk_is(c, "++") || ctk_is(c, "--")) { break; }
    break;
  }
  return type;
}

static char *c_parse_unary(compl *c) {
  if (ctk_is(c, "!")) {
    ctk_adv(c);
    char *t = c_parse_unary(c);
    int l1 = c_new_label(c), l2 = c_new_label(c);
    cb_branch(c, 0x99, l1); /* ifeq */
    cb_op(c, 0x03); cb_branch(c, 0xa7, l2);
    c_set_label(c, l1); cb_op(c, 0x04); c_set_label(c, l2);
    (void)t;
    return ddup("boolean");
  }
  if (ctk_is(c, "-")) {
    ctk_adv(c);
    char *t = c_parse_unary(c);
    if (strcmp(t, "long") == 0) cb_op(c, 0x75);
    else if (strcmp(t, "float") == 0) cb_op(c, 0x76);
    else if (strcmp(t, "double") == 0) cb_op(c, 0x77);
    else cb_op(c, 0x74);
    return t;
  }
  if (ctk_is(c, "+")) { ctk_adv(c); return c_parse_unary(c); }
  if (ctk_is(c, "++") || ctk_is(c, "--")) {
    int inc = ctk_is(c, "++");
    ctk_adv(c);
    dtok *t = ctk(c);
    clocal *l = t->type == TK_IDENT ? c_local_find(c, t->text) : NULL;
    if (l) {
      ctk_adv(c);
      c_emit_load(c, l->type, l->slot);
      cb_op_u1(c, 0x10, 1); cb_op(c, inc ? 0x60 : 0x64);
      c_emit_store(c, l->type, l->slot);
      c_emit_load(c, l->type, l->slot);
      return ddup(l->type);
    }
  }
  return c_parse_postfix(c);
}

static void c_emit_numeric_convert(compl *c, const char *from, const char *to) {
  if (!from || !to || strcmp(from, to) == 0) return;
  if (strcmp(from, "int") == 0 && strcmp(to, "long") == 0) cb_op(c, 0x85);
  else if (strcmp(from, "int") == 0 && strcmp(to, "double") == 0) cb_op(c, 0x87);
  else if (strcmp(from, "int") == 0 && strcmp(to, "float") == 0) cb_op(c, 0x86);
  else if (strcmp(from, "long") == 0 && strcmp(to, "double") == 0) cb_op(c, 0x8a);
  else if (strcmp(from, "long") == 0 && strcmp(to, "int") == 0) cb_op(c, 0x88);
  else if (strcmp(from, "double") == 0 && strcmp(to, "int") == 0) cb_op(c, 0x8e);
  else if (strcmp(from, "double") == 0 && strcmp(to, "long") == 0) cb_op(c, 0x8f);
  else if (strcmp(from, "float") == 0 && strcmp(to, "double") == 0) cb_op(c, 0x8d);
  else if (strcmp(from, "double") == 0 && strcmp(to, "float") == 0) cb_op(c, 0x90);
  else if (strcmp(from, "char") == 0 && strcmp(to, "int") == 0) {}
}
static const char *c_numeric_result(const char *a, const char *b) {
  if (strcmp(a, "double") == 0 || strcmp(b, "double") == 0) return "double";
  if (strcmp(a, "float") == 0 || strcmp(b, "float") == 0) return "float";
  if (strcmp(a, "long") == 0 || strcmp(b, "long") == 0) return "long";
  return "int";
}

static char *c_parse_mul(compl *c) {
  char *lt = c_parse_unary(c);
  while (ctk_is(c, "*") || ctk_is(c, "/") || ctk_is(c, "%")) {
    const char *op = ctk(c)->text; ctk_adv(c);
    char *rt = c_parse_unary(c);
    const char *res = c_numeric_result(lt, rt);
    c_emit_numeric_convert(c, lt, res);
    /* right value may need conversion too: need reorder impossible if right on stack on top */
    (void)rt;
    int base = strcmp(op, "*") == 0 ? 0x68 : strcmp(op, "/") == 0 ? 0x6c : 0x70;
    if (strcmp(res, "long") == 0) base += 1;
    else if (strcmp(res, "float") == 0) base += 2;
    else if (strcmp(res, "double") == 0) base += 3;
    cb_op(c, base);
    lt = ddup(res);
  }
  return lt;
}
static char *c_parse_add(compl *c) {
  char *lt = c_parse_mul(c);
  while (ctk_is(c, "+") || ctk_is(c, "-")) {
    const char *op = ctk(c)->text; ctk_adv(c);
    char *rt = c_parse_mul(c);
    if (strcmp(op, "+") == 0 && (strcmp(lt, "java.lang.String") == 0 || strcmp(rt, "java.lang.String") == 0)) {
      if (strcmp(lt, "java.lang.String") == 0 && strcmp(rt, "java.lang.String") == 0) {
        cb_op_u2(c, 0xb6, cp_method(&c->cp, "java/lang/String", "concat", "(Ljava/lang/String;)Ljava/lang/String;"));
      } else if (strcmp(lt, "java.lang.String") == 0) {
        /* convert right primitive to String via String.valueOf */
        const char *d = c_desc_for_type(rt);
        char sd[64]; snprintf(sd, sizeof sd, "(%s)Ljava/lang/String;", d);
        cb_op_u2(c, 0xb8, cp_method(&c->cp, "java/lang/String", "valueOf", sd));
        cb_op_u2(c, 0xb6, cp_method(&c->cp, "java/lang/String", "concat", "(Ljava/lang/String;)Ljava/lang/String;"));
      } else {
        /* right is String but left already on stack; attempt String.valueOf on left is too late */
        c->unsupported = 1;
        cb_op_u2(c, 0xb6, cp_method(&c->cp, "java/lang/String", "concat", "(Ljava/lang/String;)Ljava/lang/String;"));
      }
      lt = ddup("java.lang.String");
      continue;
    }
    const char *res = c_numeric_result(lt, rt);
    c_emit_numeric_convert(c, lt, res);
    (void)rt;
    int base = strcmp(op, "+") == 0 ? 0x60 : 0x64;
    if (strcmp(res, "long") == 0) base += 1;
    else if (strcmp(res, "float") == 0) base += 2;
    else if (strcmp(res, "double") == 0) base += 3;
    cb_op(c, base);
    lt = ddup(res);
  }
  return lt;
}
static char *c_parse_rel(compl *c) {
  char *lt = c_parse_add(c);
  while (ctk_is(c, "<") || ctk_is(c, ">") || ctk_is(c, "<=") || ctk_is(c, ">=")) {
    const char *op = ctk(c)->text; ctk_adv(c);
    char *rt = c_parse_add(c);
    int ltrue = c_new_label(c), lend = c_new_label(c);
    int cmp = 0xa1; /* if_icmplt */
    if (strcmp(op, "<") == 0) cmp = 0xa1; else if (strcmp(op, ">=") == 0) cmp = 0xa0;
    else if (strcmp(op, ">") == 0) cmp = 0xa3; else if (strcmp(op, "<=") == 0) cmp = 0xa2;
    cb_branch(c, cmp, ltrue);
    cb_op(c, 0x03); cb_branch(c, 0xa7, lend);
    c_set_label(c, ltrue); cb_op(c, 0x04); c_set_label(c, lend);
    (void)lt; (void)rt;
    lt = ddup("boolean");
  }
  return lt;
}
static char *c_parse_eq(compl *c) {
  char *lt = c_parse_rel(c);
  while (ctk_is(c, "==") || ctk_is(c, "!=")) {
    int eq = ctk_is(c, "=="); ctk_adv(c);
    char *rt = c_parse_rel(c);
    int ltrue = c_new_label(c), lend = c_new_label(c);
    int ref = !c_is_prim(lt) || !c_is_prim(rt);
    int cmp = ref ? (eq ? 0xa5 : 0xa6) : (eq ? 0x9f : 0xa0);
    cb_branch(c, cmp, ltrue);
    cb_op(c, 0x03); cb_branch(c, 0xa7, lend);
    c_set_label(c, ltrue); cb_op(c, 0x04); c_set_label(c, lend);
    lt = ddup("boolean");
  }
  return lt;
}
static char *c_parse_and(compl *c) {
  char *lt = c_parse_eq(c);
  while (ctk_is(c, "&&")) {
    ctk_adv(c);
    int lfalse = c_new_label(c), lend = c_new_label(c);
    cb_branch(c, 0x99, lfalse);
    c_parse_eq(c);
    cb_branch(c, 0x99, lfalse);
    cb_op(c, 0x04); cb_branch(c, 0xa7, lend);
    c_set_label(c, lfalse); cb_op(c, 0x03); c_set_label(c, lend);
    lt = ddup("boolean");
  }
  return lt;
}
static char *c_parse_or(compl *c) {
  char *lt = c_parse_and(c);
  while (ctk_is(c, "||")) {
    ctk_adv(c);
    int ltrue = c_new_label(c), lend = c_new_label(c);
    cb_branch(c, 0x9a, ltrue); /* ifne */
    c_parse_and(c);
    cb_branch(c, 0x9a, ltrue);
    cb_op(c, 0x03); cb_branch(c, 0xa7, lend);
    c_set_label(c, ltrue); cb_op(c, 0x04); c_set_label(c, lend);
    lt = ddup("boolean");
  }
  return lt;
}
static char *c_parse_expr(compl *c) {
  return c_parse_or(c);
}

/* Statements */
static int c_looks_like_decl(compl *c) {
  int p = c->pos;
  if (p < c->ntoks && strcmp(c->toks[p].text, "final") == 0) p++;
  if (p >= c->ntoks || c->toks[p].type != TK_IDENT) return 0;
  const char *t = c->toks[p].text;
  static const char *kw[] = {"return", "if", "else", "while", "for", "do", "switch", "case",
      "try", "catch", "finally", "throw", "new", "this", "super", "true", "false", "null",
      "break", "continue", "synchronized", "assert"};
  for (size_t i = 0; i < sizeof(kw) / sizeof(kw[0]); i++)
    if (strcmp(t, kw[i]) == 0) return 0;
  p++;
  while (p + 1 < c->ntoks && strcmp(c->toks[p].text, ".") == 0 &&
         c->toks[p + 1].type == TK_IDENT) p += 2;
  if (p < c->ntoks && strcmp(c->toks[p].text, "<") == 0) {
    int depth = 0;
    while (p < c->ntoks) {
      if (strcmp(c->toks[p].text, "<") == 0) depth++;
      else if (strcmp(c->toks[p].text, ">") == 0) { p++; if (--depth <= 0) break; continue; }
      else if (strcmp(c->toks[p].text, ">>") == 0) { p++; depth -= 2; if (depth <= 0) break; continue; }
      p++;
    }
  }
  while (p + 1 < c->ntoks && strcmp(c->toks[p].text, "[") == 0 &&
         strcmp(c->toks[p + 1].text, "]") == 0) p += 2;
  if (p >= c->ntoks || c->toks[p].type != TK_IDENT) return 0;
  p++;
  if (p >= c->ntoks) return 0;
  const char *n = c->toks[p].text;
  return strcmp(n, "=") == 0 || strcmp(n, ";") == 0 || strcmp(n, ",") == 0 ||
         strcmp(n, "[") == 0;
}

static int c_is_lvalue_token(compl *c, const char *name, clocal **loc_out, cfield **field_out) {
  clocal *l = c_local_find(c, name);
  if (l) { if (loc_out) *loc_out = l; if (field_out) *field_out = NULL; return 1; }
  cfield *f = c_field_find(c->cls, name);
  if (f) { if (field_out) *field_out = f; if (loc_out) *loc_out = NULL; return 1; }
  return 0;
}

static void c_emit_store_lvalue(compl *c, clocal *l, cfield *f) {
  if (l) { c_emit_store(c, l->type, l->slot); return; }
  if (!f) { c_emit_pop(c, "int"); return; }
  const char *owner = c->cls ? c->cls->name : "java/lang/Object";
  if (f->is_static) cb_op_u2(c, 0xb3, cp_field(&c->cp, owner, f->name, f->desc));
  else cb_op_u2(c, 0xb5, cp_field(&c->cp, owner, f->name, f->desc));
}
static void c_emit_load_field_or_local(compl *c, clocal *l, cfield *f) {
  if (l) { c_emit_load(c, l->type, l->slot); return; }
  if (!f) { c_emit_default(c, "int"); return; }
  const char *owner = c->cls ? c->cls->name : "java/lang/Object";
  if (f->is_static) cb_op_u2(c, 0xb2, cp_field(&c->cp, owner, f->name, f->desc));
  else {
    c_emit_load(c, "ref", 0);
    cb_op_u2(c, 0xb4, cp_field(&c->cp, owner, f->name, f->desc));
  }
}

static void c_compile_stmt(compl *c);

static void c_compile_block(compl *c) {
  while (ctk(c)->type != TK_EOF && !ctk_is(c, "}")) {
    int before = c->pos;
    c_compile_stmt(c);
    if (c->pos == before) ctk_adv(c);
  }
}

static void c_check_type_assign(compl *c, const char *decl_type, const char *expr_type,
                                dtok *start_tok, dtok *end_tok) {
  if (!decl_type || !expr_type) return;
  if (strcmp(decl_type, "void") == 0 || strcmp(expr_type, "void") == 0) return;
  if (!c_param_type_ok(expr_type, decl_type) &&
      !(c_is_prim(decl_type) && c_is_prim(expr_type))) {
    char msg[256];
    const char *friendly = expr_type;
    if (strcmp(expr_type, "java.lang.String") == 0) friendly = "String";
    if (c_is_prim(decl_type)) {
      snprintf(msg, sizeof msg, "incompatible types: %s cannot be converted to %s", friendly, decl_type);
    } else {
      snprintf(msg, sizeof msg, "incompatible types: %s cannot be converted to %s", friendly, decl_type);
    }
    c_error_span(c, start_tok, end_tok, "compiler.err.prob.found.req", msg);
  }
}

static void c_compile_local_decl(compl *c) {
  ctk_accept(c, "final");
  dtok *tt = ctk(c);
  char *raw = c_parse_type_like(c);
  char *decl = c_resolve_type(c->cls, raw);
  (void)tt;
  /* parse declarators */
  for (;;) {
    if (ctk(c)->type != TK_IDENT) break;
    dtok *nt = ctk(c);
    char *name = ddup(nt->text);
    ctk_adv(c);
    char *ty = ddup(decl);
    while (ctk_is(c, "[") && ctk_isn(c, 1, "]")) {
      ctk_adv(c); ctk_adv(c);
      size_t n = strlen(ty);
      char *nt2 = (char *)GC_MALLOC(n + 3); snprintf(nt2, n + 3, "%s[]", ty); ty = nt2;
    }
    if (ctk_accept(c, "=")) {
      dtok *et = ctk(c);
      char *et_type = c_parse_expr(c);
      /* find expression end token for span */
      dtok *endt = c->pos > 0 ? &c->toks[c->pos - 1] : et;
      c_check_type_assign(c, ty, et_type, et, endt);
    } else {
      c_emit_default(c, ty);
    }
    clocal *l = c_local_add(c, name, ty);
    if (l) c_emit_store(c, ty, l->slot);
    else c_emit_pop(c, ty);
    if (c->max_locals < c->next_slot) c->max_locals = c->next_slot;
    if (!ctk_accept(c, ",")) break;
  }
  if (!ctk_accept(c, ";")) {
    if (!ctk_is(c, "}") && ctk(c)->type != TK_EOF) {
      char msg[128];
      snprintf(msg, sizeof msg, "';' expected");
      c_error_at(c, ctk(c), "compiler.err.expected", msg);
    }
  }
}

static void c_compile_assign(compl *c) {
  dtok *nt = ctk(c);
  char *name = ddup(nt->text);
  clocal *l = NULL; cfield *f = NULL;
  if (!c_is_lvalue_token(c, name, &l, &f)) {
    /* maybe this.field = ... */
    c_parse_expr(c);
    ctk_accept(c, ";");
    return;
  }
  ctk_adv(c);
  if (ctk_is(c, "++") || ctk_is(c, "--")) {
    int inc = ctk_is(c, "++"); ctk_adv(c);
    c_emit_load_field_or_local(c, l, f);
    cb_op_u1(c, 0x10, 1); cb_op(c, inc ? 0x60 : 0x64);
    if (f && !f->is_static) {
      /* need objectref under value; re-load this then value ordering impossible; use temp local */
      clocal *tmp = c_local_add(c, "$inc", "int");
      if (tmp) {
        c_emit_store(c, "int", tmp->slot);
        c_emit_load(c, "ref", 0);
        c_emit_load(c, "int", tmp->slot);
        c_emit_store_lvalue(c, NULL, f);
      }
    } else c_emit_store_lvalue(c, l, f);
    ctk_accept(c, ";");
    return;
  }
  const char *op = NULL;
  if (ctk_is(c, "=") || ctk_is(c, "+=") || ctk_is(c, "-=") || ctk_is(c, "*=") || ctk_is(c, "/=")) {
    op = ctk(c)->text; ctk_adv(c);
  } else {
    /* not assignment: expression starting with identifier; restore? we consumed token */
    /* put it back */
    c->pos--;
    c_parse_expr(c);
    ctk_accept(c, ";");
    return;
  }
  dtok *et = ctk(c);
  if (f && !f->is_static && strcmp(op, "=") == 0) c_emit_load(c, "ref", 0);
  if (strcmp(op, "=") != 0) {
    c_emit_load_field_or_local(c, l, f);
  }
  char *et_type = c_parse_expr(c);
  dtok *endt = c->pos > 0 ? &c->toks[c->pos - 1] : et;
  if (strcmp(op, "=") == 0) {
    c_check_type_assign(c, l ? l->type : (f ? f->type : et_type), et_type, et, endt);
  } else {
    int base = strcmp(op, "+=") == 0 ? 0x60 : strcmp(op, "-=") == 0 ? 0x64 :
               strcmp(op, "*=") == 0 ? 0x68 : 0x6c;
    cb_op(c, base);
  }
  if (f && !f->is_static) {
    /* stack currently [this? maybe already pushed, value] for "=" yes; for op= we loaded this? no */
    if (strcmp(op, "=") != 0) {
      /* value on stack; need this under it: store temp then reorder */
      const char *vt = l ? l->type : (f ? f->type : "int");
      clocal *tmp = c_local_add(c, "$asg", vt);
      if (tmp) {
        c_emit_store(c, vt, tmp->slot);
        c_emit_load(c, "ref", 0);
        c_emit_load(c, vt, tmp->slot);
      }
    }
    c_emit_store_lvalue(c, NULL, f);
  } else c_emit_store_lvalue(c, l, f);
  if (!ctk_accept(c, ";") && !ctk_is(c, "}") && ctk(c)->type != TK_EOF) {
    c_error_at(c, ctk(c), "compiler.err.expected", "';' expected");
  }
}

static void c_compile_stmt(compl *c) {
  if (ctk_accept(c, ";")) return;
  if (c->cur && c->cur->is_ctor && (ctk_is(c, "this") || ctk_is(c, "super")) && ctk_isn(c, 1, "(")) {
    ctk_adv(c);
    if (ctk_is(c, "(")) {
      int depth = 0;
      while (ctk(c)->type != TK_EOF) {
        if (ctk_is(c, "(")) depth++;
        else if (ctk_is(c, ")")) { ctk_adv(c); if (--depth <= 0) break; continue; }
        ctk_adv(c);
      }
    }
    ctk_accept(c, ";");
    return;
  }
  if (ctk_is(c, "{")) {
    ctk_adv(c);
    c_compile_block(c);
    ctk_accept(c, "}");
    return;
  }
  if (ctk_is(c, "return")) {
    ctk_adv(c);
    if (ctk_accept(c, ";")) {
      const char *rt = c->cur ? c->cur->ret : "void";
      if (rt && strcmp(rt, "void") == 0) cb_op(c, 0xb1);
      else {
        c_emit_default(c, rt);
        if (!rt || !c_is_prim(rt)) cb_op(c, 0xb0);
        else if (strcmp(rt, "long") == 0) cb_op(c, 0xad);
        else if (strcmp(rt, "float") == 0) cb_op(c, 0xae);
        else if (strcmp(rt, "double") == 0) cb_op(c, 0xaf);
        else cb_op(c, 0xac);
      }
      return;
    }
    /* handle `return this(...)` / `super(...)` in constructors: emit super call */
    if (c->cur && c->cur->is_ctor && (ctk_is(c, "this") || ctk_is(c, "super")) && ctk_isn(c, 1, "(")) {
      int is_this = ctk_is(c, "this");
      ctk_adv(c);
      char *argtypes[32]; int argn = 0; memset(argtypes, 0, sizeof argtypes);
      ctk_accept(c, "(");
      while (!ctk_is(c, ")") && ctk(c)->type != TK_EOF) {
        char *at = c_parse_expr(c);
        if (argn < 32) argtypes[argn] = at; argn++;
        if (!ctk_accept(c, ",")) break;
      }
      ctk_accept(c, ")");
      /* emit receiver and call: args already emitted; cannot insert aload_0 before args.
         For no-arg super()/this() the args list is empty, so emit safely. */
      if (argn == 0) {
        c_emit_load(c, "ref", 0);
        const char *owner = is_this ? c->cls->name : "java/lang/Object";
        cb_op_u2(c, 0xb7, cp_method(&c->cp, owner, "<init>", "()V"));
      }
      ctk_accept(c, ";");
      return;
    }
    char *ty = c_parse_expr(c);
    const char *rt = c->cur ? c->cur->ret : ty;
    if (strcmp(rt, "void") == 0) {
      c_emit_pop(c, ty);
    } else if (!rt || !c_is_prim(rt)) cb_op(c, 0xb0);
    else if (strcmp(rt, "long") == 0) cb_op(c, 0xad);
    else if (strcmp(rt, "float") == 0) cb_op(c, 0xae);
    else if (strcmp(rt, "double") == 0) cb_op(c, 0xaf);
    else cb_op(c, 0xac);
    ctk_accept(c, ";");
    return;
  }
  if (ctk_is(c, "if")) {
    ctk_adv(c);
    ctk_accept(c, "(");
    c_parse_expr(c);
    ctk_accept(c, ")");
    int lfalse = c_new_label(c), lend = c_new_label(c);
    cb_branch(c, 0x99, lfalse);
    c_compile_stmt(c);
    if (ctk_accept(c, "else")) {
      cb_branch(c, 0xa7, lend);
      c_set_label(c, lfalse);
      c_compile_stmt(c);
      c_set_label(c, lend);
    } else {
      c_set_label(c, lfalse);
      c_set_label(c, lend);
    }
    return;
  }
  if (ctk_is(c, "while")) {
    ctk_adv(c);
    int lstart = c_new_label(c), lend = c_new_label(c);
    c_set_label(c, lstart);
    ctk_accept(c, "(");
    c_parse_expr(c);
    ctk_accept(c, ")");
    cb_branch(c, 0x99, lend);
    c_compile_stmt(c);
    cb_branch(c, 0xa7, lstart);
    c_set_label(c, lend);
    return;
  }
  if (ctk_is(c, "for")) {
    ctk_adv(c);
    ctk_accept(c, "(");
    if (!ctk_is(c, ";")) {
      if (c_looks_like_decl(c)) c_compile_local_decl(c);
      else { c_parse_expr(c); ctk_accept(c, ";"); }
    } else ctk_adv(c);
    int lstart = c_new_label(c), lend = c_new_label(c);
    c_set_label(c, lstart);
    if (!ctk_is(c, ";")) c_parse_expr(c);
    ctk_accept(c, ";");
    /* find matching ) and save update range */
    int upd_start = c->pos;
    int depth = 1;
    while (c->pos < c->end && depth > 0) {
      if (ctk_is(c, "(")) depth++;
      else if (ctk_is(c, ")")) { depth--; if (depth == 0) break; }
      ctk_adv(c);
    }
    int upd_end = c->pos;
    ctk_accept(c, ")");
    cb_branch(c, 0x99, lend);
    int body_pos = c->pos;
    /* compile body */
    c_compile_stmt(c);
    int after_body = c->pos;
    /* compile update by temporarily jumping */
    c->pos = upd_start;
    while (c->pos < upd_end && !ctk_is(c, ")")) {
      c_parse_expr(c);
      if (!ctk_accept(c, ",")) break;
    }
    cb_branch(c, 0xa7, lstart);
    c_set_label(c, lend);
    c->pos = after_body;
    (void)body_pos;
    return;
  }
  if (ctk_is(c, "do")) {
    ctk_adv(c);
    int lstart = c_new_label(c), ltrue = c_new_label(c);
    c_set_label(c, lstart);
    c_compile_stmt(c);
    if (ctk_accept(c, "while")) {
      ctk_accept(c, "(");
      c_parse_expr(c);
      ctk_accept(c, ")");
      ctk_accept(c, ";");
      cb_branch(c, 0x9a, lstart);
    }
    c_set_label(c, ltrue);
    return;
  }
  if (ctk_is(c, "break") || ctk_is(c, "continue") || ctk_is(c, "throw") ||
      ctk_is(c, "switch") || ctk_is(c, "try") || ctk_is(c, "synchronized") || ctk_is(c, "assert")) {
    /* unsupported control flow: mark and skip statement conservatively */
    c->unsupported = 1;
    const char *kw = ctk(c)->text;
    ctk_adv(c);
    if (strcmp(kw, "break") == 0 || strcmp(kw, "continue") == 0) {
      while (!ctk_is(c, ";") && ctk(c)->type != TK_EOF && !ctk_is(c, "}")) ctk_adv(c);
      ctk_accept(c, ";");
      return;
    }
    if (ctk_is(c, "(")) {
      int depth = 0;
      while (ctk(c)->type != TK_EOF) {
        if (ctk_is(c, "(")) depth++;
        else if (ctk_is(c, ")")) { ctk_adv(c); if (--depth <= 0) break; continue; }
        ctk_adv(c);
      }
    }
    if (ctk_is(c, "{")) {
      int depth = 0;
      while (ctk(c)->type != TK_EOF) {
        if (ctk_is(c, "{")) depth++;
        else if (ctk_is(c, "}")) { ctk_adv(c); if (--depth <= 0) break; continue; }
        ctk_adv(c);
      }
    } else {
      while (!ctk_is(c, ";") && ctk(c)->type != TK_EOF && !ctk_is(c, "}")) ctk_adv(c);
      ctk_accept(c, ";");
    }
    return;
  }
  if (c_looks_like_decl(c)) {
    c_compile_local_decl(c);
    return;
  }
  if (ctk(c)->type == TK_IDENT && !ctk_isn(c, 1, ".") && !ctk_isn(c, 1, "(") &&
      (ctk_isn(c, 1, "=") || ctk_isn(c, 1, "+=") || ctk_isn(c, 1, "-=") ||
       ctk_isn(c, 1, "++") || ctk_isn(c, 1, "--") || ctk_isn(c, 1, "*=") || ctk_isn(c, 1, "/="))) {
    c_compile_assign(c);
    return;
  }
  char *ty = c_parse_expr(c);
  c_emit_pop(c, ty);
  if (!ctk_accept(c, ";")) {
    if (!ctk_is(c, "}") && ctk(c)->type != TK_EOF)
      c_error_at(c, ctk(c), "compiler.err.expected", "';' expected");
  }
}

/* Class-file writer */
static void cb_attr(cbytes *out, int cp_idx, const cbytes *attr) {
  cb_u2(out, cp_idx);
  cb_u4(out, (uint32_t)attr->n);
  cb_bytes(out, attr->p, attr->n);
}

static int c_compile_method_code(compl *c, cmethod *m, cclass *cls) {
  c->cur = m;
  c->unsupported = 0;
  c->code.p = NULL; c->code.n = 0; c->code.cap = 0;
  c->max_stack = 64;
  c->max_locals = 1;
  c->nlabels = 0;
  c->npatch = 0;
  c->nlocals = 0;
  c->next_slot = 0;
  c->emit = 1;
  if (!m->is_static) {
    clocal *l = c_local_add(c, "this", "ref");
    if (l) l->slot = 0;
    c->next_slot = 1;
  }
  for (int i = 0; i < m->nparams; i++) {
    c_local_add(c, m->params[i].name, m->params[i].type);
  }
  if (m->is_ctor && !cls->is_iface) {
    c_emit_load(c, "ref", 0);
    const char *sup = cls->super_name ? ct_internal(cls->super_name) : "java/lang/Object";
    cb_op_u2(c, 0xb7, cp_method(&c->cp, sup, "<init>", "()V"));
    /* non-static field initializers */
    for (int i = 0; i < cls->nfields; i++) {
      cfield *f = &cls->fields[i];
      if (f->is_static || f->init_start < 0) continue;
      c_emit_load(c, "ref", 0);
      int save_pos = c->pos, save_end = c->end;
      c->pos = f->init_start; c->end = f->init_end;
      char *ty = c_parse_expr(c);
      dtok *et = c->pos > 0 ? &c->toks[c->pos - 1] : ctk(c);
      (void)ty; (void)et;
      c_emit_store_lvalue(c, NULL, f);
      c->pos = save_pos; c->end = save_end;
    }
  }
  if (m->has_body) {
    c->pos = m->body_start + 1;
    c->end = m->body_end > m->body_start ? m->body_end - 1 : m->body_end;
    c_compile_block(c);
  }
  /* ensure a return on all paths (unreachable extra return is harmless in v49) */
  const char *rt = m->ret ? m->ret : "void";
  if (!cls->is_iface && rt) {
    if (strcmp(rt, "void") == 0) cb_op(c, 0xb1);
    else if (!c_is_prim(rt)) { c_emit_default(c, rt); cb_op(c, 0xb0); }
    else if (strcmp(rt, "long") == 0) { cb_op(c, 0x09); cb_op(c, 0xad); }
    else if (strcmp(rt, "float") == 0) { cb_op(c, 0x0b); cb_op(c, 0xae); }
    else if (strcmp(rt, "double") == 0) { cb_op(c, 0x0e); cb_op(c, 0xaf); }
    else { cb_op(c, 0x03); cb_op(c, 0xac); }
  }
  m->code = c->code;
  m->max_stack = c->max_stack < 64 ? 64 : c->max_stack;
  m->max_locals = c->next_slot + 2;
  if (m->max_locals < 4) m->max_locals = 4;
  m->unsupported = c->unsupported;
  return m->unsupported;
}

static cbytes c_emit_class_bytes(cclass *cls, compl *c, int *unsupported) {
  cbytes out = {0};
  cb_u4(&out, 0xCAFEBABEu);
  cb_u2(&out, 0);
  cb_u2(&out, 49); /* Java 5: no StackMapTable required */
  /* cp written after compiling all methods, so compile first below in caller */
  (void)cls; (void)c; (void)unsupported;
  return out;
}

static void c_emit_super_call_code(compl *c, cclass *cls, cbytes *code) {
  /* compile a synthetic default constructor */
  cmethod m; memset(&m, 0, sizeof m);
  m.name = ddup("<init>"); m.ret = ddup("void"); m.desc = ddup("()V");
  m.access = 0x0001; m.is_ctor = 1; m.has_body = 0;
  c->cur = &m;
  c->unsupported = 0;
  c->code.p = NULL; c->code.n = 0; c->code.cap = 0;
  c->max_stack = 64; c->max_locals = 8; c->nlabels = 0; c->npatch = 0; c->nlocals = 0; c->next_slot = 1;
  c->emit = 1;
  int save_pos = c->pos, save_end = c->end;
  c_emit_load(c, "ref", 0);
  const char *sup = cls->super_name ? ct_internal(cls->super_name) : "java/lang/Object";
  cb_op_u2(c, 0xb7, cp_method(&c->cp, sup, "<init>", "()V"));
  for (int i = 0; i < cls->nfields; i++) {
    cfield *f = &cls->fields[i];
    if (f->is_static || f->init_start < 0) continue;
    c_emit_load(c, "ref", 0);
    c->pos = f->init_start; c->end = f->init_end;
    c_parse_expr(c);
    c_emit_store_lvalue(c, NULL, f);
  }
  cb_op(c, 0xb1);
  c->pos = save_pos; c->end = save_end;
  *code = c->code;
  (void)m;
}

static int c_parse_method_args_count(const char *desc) {
  int n = 0;
  const char *p = strchr(desc, '(');
  if (!p) return 0;
  p++;
  while (p && *p && *p != ')') {
    while (*p == '[') p++;
    if (*p == 'L') { const char *e = strchr(p, ';'); if (!e) break; p = e + 1; n++; }
    else if (*p) { p++; n++; }
  }
  return n;
}

/* Output routing for fs/custom file managers. */
static int c_write_fs(const char *dir, const char *rel, const uint8_t *data, size_t len) {
  char path[4096];
  if (dir && *dir) snprintf(path, sizeof path, "%s/%s", dir, rel);
  else snprintf(path, sizeof path, "%s", rel);
  write_file_dirs(path, (const char *)data, len);
  return 0;
}
static int c_write_class_output(task_state *ts, cclass *cls, const uint8_t *data, size_t len) {
  if (!ts) return -1;
  char rel[2048];
  snprintf(rel, sizeof rel, "%s.class", cls->name);
  /* custom JavaFileManager output */
  int64_t fm = ts->file_manager;
  int custom = 0;
  if (fm) {
    jc_class *fk = jc_class_of(fm);
    const char *desc = "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;";
    if (jc_reflect_method_fn(fk, "getJavaFileForOutput", desc)) custom = 1;
    const char *fdesc = "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;";
    if (jc_reflect_method_fn(fk, "getFileForOutput", fdesc)) custom = 1;
  }
  const char *outdir = NULL;
  for (int i = 0; i + 1 < ts->options.n; i++)
    if (strcmp(ts->options.v[i], "-d") == 0) outdir = ts->options.v[i + 1];
  if (!custom && outdir) return c_write_fs(outdir, rel, data, len);
  if (!custom && fm) {
    int64_t locs = jc_tool_sfm_getLocation(fm, jc_tool_stdloc_const(0));
    dptrs objs = {0};
    read_objects(locs, &objs);
    for (int i = 0; i < objs.n; i++) {
      int64_t v = (int64_t)(intptr_t)objs.v[i];
      if (jc_class_of(v) && strcmp(jc_class_of(v)->name, "java/io/File") == 0) {
        char *p = dutf8(jc_file_getPath(v));
        if (p) return c_write_fs(p, rel, data, len);
      }
    }
  }
  if (custom && fm) {
    char *dot = ddup(cls->name);
    for (char *q = dot; *q; q++) if (*q == '/') *q = '.';
    int64_t fo = jc_tool_fm_getJavaFileForOutput(fm, jc_tool_stdloc_const(0), dstr(dot), jc_tool_jfo_kind_const(1), 0);
    if (fo) {
      void *openfn = method_fn(fo, "openOutputStream", "()Ljava/io/OutputStream;");
      if (openfn) {
        int64_t os = ((int64_t (*)(int64_t))openfn)(fo);
        if (os) {
          jc_class *ok = jc_class_of(os);
          void *w = jc_reflect_method_fn(ok, "write", "([B)V");
          if (!w) w = jc_reflect_method_fn(ok, "write", "([BII)V");
          if (w) {
            jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)len, 1);
            memcpy(a->data, data, len);
            void *wf = method_fn(os, "write", "([B)V");
            if (wf) ((void (*)(int64_t, int64_t))wf)(os, (int64_t)(intptr_t)a);
            else ((void (*)(int64_t, int64_t, int64_t, int64_t))w)(os, (int64_t)(intptr_t)a, 0, (int64_t)len);
          }
          void *cl = method_fn(os, "close", "()V");
          if (cl) ((void (*)(int64_t))cl)(os);
        }
        return 0;
      }
      char *path = dutf8(jc_tool_fo_getName(fo));
      if (path) return c_write_fs("", path, data, len);
    }
  }
  return c_write_fs(".", rel, data, len);
}

static int c_compile_class(task_state *ts, cclass *cls, compl *c, cdiag_ctx *dc) {
  /* Compile all explicitly declared methods. */
  int had_ctor = 0;
  for (int i = 0; i < cls->nmethods; i++) {
    cmethod *m = &cls->methods[i];
    if (m->is_ctor) had_ctor = 1;
    if (!m->has_body && (cls->is_iface || (m->access & 0x0400))) continue;
    if (!m->has_body && !m->is_ctor) {
      m->code.n = 0;
      continue;
    }
    c_compile_method_code(c, m, cls);
  }
  cbytes default_ctor = {0};
  if (!had_ctor) c_emit_super_call_code(c, cls, &default_ctor);
  /* static initializer if needed */
  cbytes clinit = {0};
  int has_clinit = 0;
  for (int i = 0; i < cls->nfields; i++) {
    cfield *f = &cls->fields[i];
    if (!f->is_static || f->init_start < 0) continue;
    has_clinit = 1;
  }
  if (has_clinit) {
    cmethod m; memset(&m, 0, sizeof m);
    m.name = ddup("<clinit>"); m.ret = ddup("void"); m.desc = ddup("()V");
    m.access = 0x0008; m.is_static = 1; m.has_body = 1;
    m.body_start = 0; m.body_end = 0;
    c->cur = &m; c->code.p = NULL; c->code.n = 0; c->code.cap = 0; c->max_stack = 64; c->max_locals = 8;
    c->nlabels = 0; c->npatch = 0; c->nlocals = 0; c->next_slot = 0; c->emit = 1;
    int save_pos = c->pos, save_end = c->end;
    for (int i = 0; i < cls->nfields; i++) {
      cfield *f = &cls->fields[i];
      if (!f->is_static || f->init_start < 0) continue;
      c->pos = f->init_start; c->end = f->init_end;
      char *ty = c_parse_expr(c);
      c_emit_store_lvalue(c, NULL, f);
      (void)ty;
    }
    cb_op(c, 0xb1);
    c->pos = save_pos; c->end = save_end;
    clinit = c->code;
  }
  /* Serialize constant pool and class structure. */
  cbytes out = {0};
  int this_cp = cp_class(&c->cp, cls->name);
  const char *sup_name = cls->super_name ? ct_internal(cls->super_name) : "java/lang/Object";
  if (cls->is_iface) sup_name = "java/lang/Object";
  int super_cp = cp_class(&c->cp, sup_name);
  int iface_cp[64]; int niface = 0;
  for (int i = 0; i < cls->ifaces.n && niface < 64; i++) {
    const char *it = cls->ifaces.v[i];
    if (!it || !*it) continue;
    iface_cp[niface++] = cp_class(&c->cp, ct_internal(it));
  }
  /* pre-register field/method names and attributes before writing cp_count */
  {
    int code_utf_pre = cp_utf8(&c->cp, "Code");
    for (int i = 0; i < cls->nfields; i++) {
      cp_utf8(&c->cp, cls->fields[i].name);
      cp_utf8(&c->cp, cls->fields[i].desc);
    }
    for (int i = 0; i < cls->nmethods; i++) {
      cp_utf8(&c->cp, cls->methods[i].name);
      cp_utf8(&c->cp, cls->methods[i].desc);
    }
    cp_utf8(&c->cp, "<init>");
    cp_utf8(&c->cp, "()V");
    cp_utf8(&c->cp, "<clinit>");
    (void)code_utf_pre;
  }
  cb_u4(&out, 0xCAFEBABEu);
  cb_u2(&out, 0);
  cb_u2(&out, 49);
  cb_u2(&out, c->cp.n);
  for (int i = 1; i < c->cp.n; i++) {
    cpent *e = &c->cp.v[i];
    if (e->tag == 0) { cb_u1(&out, 0); continue; } /* second long/double slot placeholder */
    cb_u1(&out, e->tag);
    switch (e->tag) {
      case 1: {
        int l = (int)strlen(e->utf ? e->utf : "");
        cb_u2(&out, l);
        cb_bytes(&out, e->utf, l);
        break;
      }
      case 7: case 8: cb_u2(&out, e->a); break;
      case 3: cb_u4(&out, (uint32_t)e->num); break;
      case 4: cb_u4(&out, (uint32_t)e->num); break;
      case 5: cb_u4(&out, (uint32_t)(e->num >> 32)); cb_u4(&out, (uint32_t)e->num); break;
      case 6: cb_u4(&out, (uint32_t)(e->num >> 32)); cb_u4(&out, (uint32_t)e->num); break;
      case 9: case 10: case 11: cb_u2(&out, e->a); cb_u2(&out, e->b); break;
      case 12: cb_u2(&out, e->a); cb_u2(&out, e->b); break;
      default: cb_u2(&out, e->a); cb_u2(&out, e->b); break;
    }
  }
  int access = cls->access;
  if (cls->is_iface) access |= 0x0200;
  cb_u2(&out, access);
  cb_u2(&out, this_cp);
  cb_u2(&out, super_cp);
  cb_u2(&out, niface);
  for (int i = 0; i < niface; i++) cb_u2(&out, iface_cp[i]);
  /* fields */
  cb_u2(&out, cls->nfields);
  for (int i = 0; i < cls->nfields; i++) {
    cfield *f = &cls->fields[i];
    cb_u2(&out, f->access ? f->access : 0x0001);
    cb_u2(&out, cp_utf8(&c->cp, f->name));
    cb_u2(&out, cp_utf8(&c->cp, f->desc));
    cb_u2(&out, 0);
  }
  /* methods */
  int nmethods = cls->nmethods + (had_ctor ? 0 : 1) + (has_clinit ? 1 : 0);
  cb_u2(&out, nmethods);
  int code_utf = cp_utf8(&c->cp, "Code");
  for (int i = 0; i < cls->nmethods + (had_ctor ? 0 : 1) + (has_clinit ? 1 : 0); i++) {
    const char *mname, *mdesc; int maccess; cbytes code; int mstack, mlocals; int has_code = 1;
    if (i < cls->nmethods) {
      cmethod *m = &cls->methods[i];
      mname = m->name; mdesc = m->desc; maccess = m->access;
      if (m->is_ctor && !(maccess & 0x0001)) maccess |= 0x0001;
      code = m->code; mstack = m->max_stack; mlocals = m->max_locals;
      if (code.n == 0 && !m->has_body) { has_code = 0; if (cls->is_iface) maccess |= 0x0400; }
    } else if (!had_ctor && i == cls->nmethods) {
      mname = "<init>"; mdesc = "()V"; maccess = 0x0001;
      code = default_ctor; mstack = 64; mlocals = 8;
    } else {
      mname = "<clinit>"; mdesc = "()V"; maccess = 0x0008;
      code = clinit; mstack = 64; mlocals = 8;
    }
    cb_u2(&out, maccess);
    cb_u2(&out, cp_utf8(&c->cp, mname));
    cb_u2(&out, cp_utf8(&c->cp, mdesc));
    if (!has_code) { cb_u2(&out, 0); continue; }
    cb_u2(&out, 1);
    cb_u2(&out, code_utf);
    cb_u4(&out, (uint32_t)(2 + 2 + 4 + code.n + 2 + 2));
    cb_u2(&out, mstack < 64 ? 64 : mstack);
    cb_u2(&out, mlocals < 8 ? 8 : mlocals);
    cb_u4(&out, (uint32_t)code.n);
    cb_bytes(&out, code.p, code.n);
    cb_u2(&out, 0);
    cb_u2(&out, 0);
  }
  /* class attributes: 0 */
  cb_u2(&out, 0);
  c_write_class_output(ts, cls, out.p, (size_t)out.n);
  (void)dc;
  return 0;
}

static int c_compile_unit(task_state *ts, cfileunit *u, cdiag_ctx *dc, compl *c, int emit) {
  /* parse declarations already done */
  int unsupported = 0;
  for (int i = 0; i < u->nclasses; i++) {
    cclass *cls = u->classes[i];
    memset(c, 0, sizeof *c);
    c->cls = cls; c->unit = u; c->dc = dc;
    c->toks = u->toks; c->ntoks = u->ntoks; c->emit = 1;
    c->cp.n = 0;
    /* compile classfile (method code and constant pool) */
    if (emit) {
      /* c_compile_class recompiles methods and resets cp; simpler: recompute within */
      compl cc; memset(&cc, 0, sizeof cc);
      cc.cls = cls; cc.unit = u; cc.dc = dc; cc.toks = u->toks; cc.ntoks = u->ntoks; cc.emit = 1;
      c_compile_class(ts, cls, &cc, dc);
    }
  }
  return unsupported;
}

/* --------------------------------------- task orchestration and invocation */
typedef struct csource_item {
  char *path;
  int64_t file_obj;
  char *content;
  int generated;
} csource_item;

static char *read_whole_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  if (n < 0) { fclose(f); return NULL; }
  fseek(f, 0, SEEK_SET);
  char *buf = (char *)GC_MALLOC((size_t)n + 1);
  size_t got = fread(buf, 1, (size_t)n, f);
  fclose(f);
  buf[got] = 0;
  return buf;
}

static char *proc_temp_dir(void) {
  const char *base = getenv("TMPDIR");
  if (!base || !*base) base = "/tmp";
  char tmpl[512];
  snprintf(tmpl, sizeof tmpl, "%s/jc-proc-XXXXXX", base);
#ifdef _WIN32
  char *res = _mktemp(tmpl);
  if (!res) snprintf(tmpl, sizeof tmpl, "%s/jc-proc-tmp", base);
  mkdir_p(tmpl);
#else
  if (mkdtemp(tmpl) == NULL) snprintf(tmpl, sizeof tmpl, "%s/jc-proc-tmp", base);
#endif
  return ddup(tmpl);
}

static void c_collect_task_sources(task_state *ts, csource_item **items_out, int *n_out) {
  int cap = 16, n = 0;
  csource_item *items = (csource_item *)GC_MALLOC(sizeof(csource_item) * (size_t)cap);
  for (int i = 0; i < ts->units.n; i++) {
    int64_t fo = ts->units.v[i];
    if (!fo) continue;
    int64_t cs = jc_tool_fo_getCharContent(fo, 1);
    char *src = dutf8(cs);
    char *name = dutf8(jc_tool_fo_getName(fo));
    if (n == cap) {
      cap *= 2;
      csource_item *ni = (csource_item *)GC_MALLOC(sizeof(csource_item) * (size_t)cap);
      memcpy(ni, items, sizeof(csource_item) * (size_t)n);
      items = ni;
    }
    items[n].path = name ? name : ddup("Unit.java");
    items[n].file_obj = fo;
    items[n].content = src ? src : ddup("");
    items[n].generated = 0;
    n++;
  }
  *items_out = items; *n_out = n;
}

static int c_compile_source_items(task_state *ts, csource_item *items, int nitems,
                                  cdiag_ctx *dc, int *unsupported_out) {
  int unsupported = 0;
  if (unsupported_out) *unsupported_out = 0;
  for (int i = 0; i < nitems; i++) {
    csource_item *it = &items[i];
    cfileunit *u = c_parse_unit(it->content, strlen(it->content), it->file_obj, it->path, dc);
    compl c;
    memset(&c, 0, sizeof c);
    c.cls = u->nclasses > 0 ? u->classes[0] : NULL;
    c.unit = u; c.dc = dc; c.toks = u->toks; c.ntoks = u->ntoks; c.emit = 1;
    for (int j = 0; j < u->nclasses; j++) {
      cclass *cls = u->classes[j];
      compl cc; memset(&cc, 0, sizeof cc);
      cc.cls = cls; cc.unit = u; cc.dc = dc; cc.toks = u->toks; cc.ntoks = u->ntoks; cc.emit = 1;
      if (c_compile_class(ts, cls, &cc, dc)) unsupported = 1;
    }
  }
  if (unsupported_out) *unsupported_out = unsupported;
  return dc->errors == 0;
}

static void c_copy_generated_sources(task_state *ts, dstrs *gen_files, int from_index) {
  const char *src_dir = NULL;
  for (int i = 0; i + 1 < ts->options.n; i++)
    if (strcmp(ts->options.v[i], "-s") == 0) src_dir = ts->options.v[i + 1];
  const char *cls_dir = NULL;
  for (int i = 0; i + 1 < ts->options.n; i++)
    if (strcmp(ts->options.v[i], "-d") == 0) cls_dir = ts->options.v[i + 1];
  for (int i = from_index; i < gen_files->n; i++) {
    const char *p = gen_files->v[i];
    char *data = read_whole_file(p);
    if (!data) continue;
    size_t len = strlen(data);
    size_t pl = strlen(p);
    if (pl >= 5 && strcmp(p + pl - 5, ".java") == 0) {
      if (src_dir) {
        const char *slash = strrchr(p, '/');
        char rel[1024];
        /* path ends gen_dir/pkg/File.java: locate after gen_dir marker if present */
        const char *jc = strstr(p, "jc-proc-");
        if (jc) {
          const char *q = strchr(jc, '/');
          if (q) snprintf(rel, sizeof rel, "%s", q + 1);
          else snprintf(rel, sizeof rel, "%s", slash ? slash + 1 : p);
        } else snprintf(rel, sizeof rel, "%s", slash ? slash + 1 : p);
        c_write_fs(src_dir, rel, (const uint8_t *)data, len);
      }
    } else if (pl >= 6 && strcmp(p + pl - 6, ".class") == 0) {
      if (cls_dir) {
        const char *slash = strrchr(p, '/');
        c_write_fs(cls_dir, slash ? slash + 1 : p, (const uint8_t *)data, len);
      }
    }
  }
}

static int run_processors(task_state *ts, csource_item *items, int nitems, cdiag_ctx *dc, int *ok_out) {
  doc_ctx *dctx = (doc_ctx *)GC_MALLOC(sizeof(doc_ctx));
  dctx->file_manager = ts->file_manager;
  dctx->listener = ts->listener;
  dctx->out_writer = ts->out_writer;
  dctx->locale = ts->locale;
  dctx->source_version = 21;
  for (int i = 0; i < nitems; i++)
    doc_parse_source(dctx, items[i].path, items[i].file_obj, items[i].content, strlen(items[i].content));
  jc_proc_ctx *pc = (jc_proc_ctx *)GC_MALLOC(sizeof(jc_proc_ctx));
  pc->doc = dctx;
  pc->ts = ts;
  pc->gen_dir = proc_temp_dir();
  dctx->proc_ctx = pc;
  dptrs procs = {0};
  read_objects(ts->processors, &procs);
  if (procs.n == 0) { *ok_out = 0; return 1; }
  int64_t env = new_obj("jc/ProcessingEnvironmentImpl");
  *(void **)((char *)(intptr_t)env + 8) = dctx;
  *(void **)((char *)(intptr_t)env + 16) = pc;
  for (int i = 0; i < procs.n; i++) {
    int64_t p = (int64_t)(intptr_t)procs.v[i];
    if (!p) continue;
    jc_tool_processor_init(p, env);
  }
  for (int round = 0; round < 3; round++) {
    int64_t annos = new_set();
    if (round == 0) {
      /* include annotation type elements used in the sources */
      for (int i = 0; i < dctx->nelems; i++) {
        doc_elem *e = dctx->elems[i];
        for (int j = 0; j < e->annotations.n; j++) {
          doc_elem *at = ctx_find_type(dctx, e->annotations.v[j]);
          if (at) jc_set_add(annos, doc_elem_obj(at));
        }
      }
    }
    int64_t re = new_obj("jc/RoundEnvironmentImpl");
    *(void **)((char *)(intptr_t)re + 8) = pc;
    *(int32_t *)((char *)(intptr_t)re + 16) = round >= 2 ? 1 : 0;
    for (int i = 0; i < procs.n; i++) {
      int64_t p = (int64_t)(intptr_t)procs.v[i];
      if (!p) continue;
      jc_tool_processor_process(p, annos, re);
    }
    /* if generated files appeared, parse them for next round */
    int before = pc->gen_files.n;
    int new_java = 0;
    for (int i = 0; i < pc->gen_files.n; i++) {
      const char *path = pc->gen_files.v[i];
      size_t l = strlen(path);
      if (l >= 5 && strcmp(path + l - 5, ".java") == 0) {
        char *src = read_whole_file(path);
        if (src) {
          doc_parse_source(dctx, path, 0, src, strlen(src));
          new_java++;
        }
      }
    }
    if (new_java == 0 && round >= 1) break;
    if (before == pc->gen_files.n && round >= 1) break;
  }
  /* compile original + generated java sources */
  int cap = nitems + pc->gen_files.n + 4;
  csource_item *all = (csource_item *)GC_MALLOC(sizeof(csource_item) * (size_t)cap);
  int nall = 0;
  for (int i = 0; i < nitems; i++) all[nall++] = items[i];
  for (int i = 0; i < pc->gen_files.n; i++) {
    const char *path = pc->gen_files.v[i];
    size_t l = strlen(path);
    if (l < 5 || strcmp(path + l - 5, ".java") != 0) continue;
    char *src = read_whole_file(path);
    if (!src) continue;
    all[nall].path = ddup(path);
    all[nall].file_obj = make_fo_path(path, 0);
    all[nall].content = src;
    all[nall].generated = 1;
    nall++;
  }
  int unsupported = 0;
  int ok = c_compile_source_items(ts, all, nall, dc, &unsupported);
  /* copy generated source/class files to configured locations */
  c_copy_generated_sources(ts, &pc->gen_files, 0);
  /* copy processor-created class files to CLASS_OUTPUT too */
  for (int i = 0; i < pc->gen_files.n; i++) {
    const char *path = pc->gen_files.v[i];
    size_t l = strlen(path);
    if (l < 6 || strcmp(path + l - 6, ".class") != 0) continue;
    char *data = read_whole_file(path);
    if (!data) continue;
    const char *outdir = NULL;
    for (int j = 0; j + 1 < ts->options.n; j++)
      if (strcmp(ts->options.v[j], "-d") == 0) outdir = ts->options.v[j + 1];
    if (outdir) {
      const char *slash = strrchr(path, '/');
      c_write_fs(outdir, slash ? slash + 1 : path, (const uint8_t *)data, strlen(data));
    }
  }
  *ok_out = ok && !unsupported;
  (void)pc;
  return 1;
}

int jc_native_task_run(void *tsv, int *ok) {
  task_state *ts = (task_state *)tsv;
  if (ok) *ok = 0;
  if (!ts) return 0;
  cdiag_ctx dc = { ts, 0 };
  csource_item *items = NULL; int nitems = 0;
  c_collect_task_sources(ts, &items, &nitems);
  if (nitems == 0) return 0;
  if (ts->processors != 0) {
    int okv = 0;
    run_processors(ts, items, nitems, &dc, &okv);
    if (ok) *ok = okv && dc.errors == 0;
    return 1;
  }
  int unsupported = 0;
  int okv = c_compile_source_items(ts, items, nitems, &dc, &unsupported);
  if (unsupported && jc_host_javac_available()) return 0; /* let host javac handle full language */
  if (ok) *ok = okv && dc.errors == 0;
  return 1;
}

static task_state *c_task_from_args(int64_t args_arr) {
  task_state *st = (task_state *)GC_MALLOC(sizeof(task_state));
  jc_array *arr = (jc_array *)(intptr_t)args_arr;
  int64_t *slots = arr ? (int64_t *)arr->data : NULL;
  int32_t n = arr ? arr->length : 0;
  static const char *opts_with_arg[] = {"-d", "-s", "-cp", "-classpath", "-sourcepath",
      "-encoding", "-source", "-target", "--release", "-processor", "-processorpath",
      "-bootclasspath", "-extdirs", "-locale", "-implicit", "--module-path", "-p",
      "--add-modules", "--add-exports", "--add-opens", "-h"};
  for (int32_t i = 0; i < n; i++) {
    char *a = dutf8(slots[i]);
    if (!a) continue;
    int with_arg = 0;
    for (size_t k = 0; k < sizeof(opts_with_arg) / sizeof(opts_with_arg[0]); k++)
      if (strcmp(a, opts_with_arg[k]) == 0) { with_arg = 1; break; }
    if (a[0] == '-') {
      ds_pushc((dstrs *)&st->options, a);
      if (with_arg && i + 1 < n) {
        char *v = dutf8(slots[++i]);
        ds_pushc((dstrs *)&st->options, v ? v : "");
      }
      continue;
    }
    /* source file */
    int64_t fo = make_fo_path(a, 0);
    dp_push((dptrs *)&st->units, (void *)(intptr_t)fo);
  }
  return st;
}

int jc_native_compile_args_streams(int64_t args_arr, int64_t out_stream, int64_t err_stream) {
  task_state *ts = c_task_from_args(args_arr);
  cdiag_ctx dc = { ts, 0 };
  if (err_stream) {
    int64_t w = new_obj("java/io/OutputStreamWriter");
    jc_writer_stream_init(w, err_stream);
    ts->out_writer = w;
  }
  csource_item *items = NULL; int nitems = 0;
  c_collect_task_sources(ts, &items, &nitems);
  int unsupported = 0;
  int ok = nitems > 0 ? c_compile_source_items(ts, items, nitems, &dc, &unsupported) : 0;
  if (ts->out_writer) jc_writer_flush(ts->out_writer);
  (void)out_stream;
  return (ok && dc.errors == 0) ? 0 : 1;
}

int jc_native_main_compile(int64_t args_arr, int64_t pw_out, int64_t pw_err) {
  task_state *ts = c_task_from_args(args_arr);
  cdiag_ctx dc = { ts, 0 };
  if (pw_err) ts->out_writer = pw_err;
  else if (pw_out) ts->out_writer = pw_out;
  csource_item *items = NULL; int nitems = 0;
  c_collect_task_sources(ts, &items, &nitems);
  int unsupported = 0;
  int ok = nitems > 0 ? c_compile_source_items(ts, items, nitems, &dc, &unsupported) : 0;
  if (pw_err) jc_pw_flush(pw_err);
  if (pw_out) jc_pw_flush(pw_out);
  return (ok && dc.errors == 0) ? 0 : 1;
}

/* JavacTask parse/analyze helpers. */
int64_t jc_doc_unit_source(int64_t o) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  if (k && strcmp(k->name, "jc/CompilationUnitImpl") == 0)
    return *(int64_t *)((char *)(intptr_t)o + 8);
  return 0;
}
int64_t jc_doc_unit_types(int64_t o) {
  if (!o) return new_list();
  jc_class *k = jc_class_of(o);
  if (k && strcmp(k->name, "jc/CompilationUnitImpl") == 0) {
    int64_t l = *(int64_t *)((char *)(intptr_t)o + 16);
    if (l) return l;
  }
  return new_list();
}
int64_t jc_doc_unit_empty(int64_t o) { (void)o; return new_list(); }

static doc_ctx *ctx_from_task_units(task_state *ts) {
  doc_ctx *ctx = (doc_ctx *)GC_MALLOC(sizeof(doc_ctx));
  ctx->file_manager = ts ? ts->file_manager : 0;
  ctx->source_version = 21;
  if (!ts) return ctx;
  for (int i = 0; i < ts->units.n; i++) {
    int64_t fo = ts->units.v[i];
    if (!fo) continue;
    int64_t cs = jc_tool_fo_getCharContent(fo, 1);
    char *src = dutf8(cs);
    char *path = dutf8(jc_tool_fo_getName(fo));
    doc_parse_source(ctx, path ? path : "", fo, src ? src : "", src ? strlen(src) : 0);
  }
  return ctx;
}
int64_t jc_native_task_parse(void *tsv) {
  task_state *ts = (task_state *)tsv;
  doc_ctx *ctx = ctx_from_task_units(ts);
  int64_t list = new_list();
  if (!ts) return list;
  for (int i = 0; i < ts->units.n; i++) {
    int64_t fo = ts->units.v[i];
    if (!fo) continue;
    int64_t u = new_obj("jc/CompilationUnitImpl");
    *(int64_t *)((char *)(intptr_t)u + 8) = fo;
    int64_t types = new_list();
    char *path = dutf8(jc_tool_fo_getName(fo));
    for (int j = 0; j < ctx->ntypes; j++) {
      doc_elem *e = ctx->types[j];
      if (!elem_is_top(e)) continue;
      if (path && e->file_obj && e->file_obj != fo) continue;
      list_add(types, doc_elem_obj(e));
    }
    *(int64_t *)((char *)(intptr_t)u + 16) = types;
    list_add(list, u);
  }
  return list;
}
int64_t jc_native_task_analyze(void *tsv) {
  task_state *ts = (task_state *)tsv;
  doc_ctx *ctx = ctx_from_task_units(ts);
  int64_t list = new_list();
  for (int i = 0; i < ctx->ntypes; i++) {
    doc_elem *e = ctx->types[i];
    if (!elem_is_top(e)) continue;
    list_add(list, doc_elem_obj(e));
  }
  return list;
}
