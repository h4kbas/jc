/* Runtime annotations, repeatable containers and AnnotatedType reflection. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_annotation_entry {
  jc_class *owner;
  const char *member;
  const char *desc;
  int32_t kind;      /* 0 class, 1 method/ctor, 2 field */
  int32_t target;    /* -1 declaration, otherwise JVMS target_type */
  int32_t index;     /* target_info index (supertype/param/throws/etc) */
  int32_t retention; /* 0 source, 1 class, 2 runtime */
  const uint8_t *path;
  int32_t path_len;
  jc_class *anno;
  int64_t (*factory)(void);
} jc_annotation_entry;

typedef struct jc_anno_elem {
  const char *name;
  const char *desc;
  int32_t offset;
  int32_t _pad;
} jc_anno_elem;

typedef struct jc_anno_type {
  jc_class *anno;
  jc_class *impl;
  jc_class *container;
  int32_t retention;
  int32_t flags; /* bit 0: @Inherited */
  int32_t elem_count;
  int32_t _pad;
  const jc_anno_elem *elems;
} jc_anno_type;

typedef struct jc_type_node {
  int32_t kind;
  int32_t flags;
  const char *name;
  const char *desc;
  const int32_t *edges;
  int32_t owner;
  int32_t comp;
  int32_t arg_start;
  int32_t arg_count;
  int32_t bound_start;
  int32_t bound_count;
} jc_type_node;

typedef struct jc_annotated_root {
  jc_class *owner;
  const char *member;
  const char *desc;
  int32_t context;
  int32_t index;
  const jc_type_node *nodes;
} jc_annotated_root;

typedef struct jc_annotated_impl {
  jc_class *klass;
  const jc_type_node *nodes;
  int32_t node_index;
  int32_t context;
  int64_t owner;
  const char *member;
  const char *desc;
  int32_t index;
  int32_t path_len;
  uint8_t *path;
} jc_annotated_impl;

typedef struct jc_type_impl {
  jc_class *klass;
  const jc_type_node *nodes;
  int32_t node_index;
  int32_t _pad;
  int64_t owner;
  const char *member;
  const char *desc;
  int32_t context;
  int32_t _pad2;
} jc_type_impl;

#define recordComponentContext 0x30

static const jc_annotation_entry *g_annos;
static int32_t g_count;
static const jc_anno_type *g_types;
static int32_t g_type_count;
static const jc_annotated_root *g_roots;
static int32_t g_root_count;

void jc_register_annotations(const jc_annotation_entry *entries, int32_t count) {
  g_annos = entries;
  g_count = count;
}

void jc_register_anno_types(const jc_anno_type *types, int32_t count) {
  g_types = types;
  g_type_count = count;
}

void jc_register_annotated_roots(const jc_annotated_root *roots, int32_t count) {
  g_roots = roots;
  g_root_count = count;
}

static int class_ptr_eq(jc_class *a, jc_class *b) {
  if (a == b) return 1;
  if (a == NULL || b == NULL) return 0;
  return jc_class_canonical(a) == jc_class_canonical(b);
}

static int anno_ptr_eq(jc_class *a, int64_t anno) {
  if ((int64_t)(intptr_t)a == anno) return 1;
  if (a == NULL || anno == 0) return 0;
  return jc_class_canonical(a) == jc_class_canonical((jc_class *)(intptr_t)anno);
}

static const jc_anno_type *anno_type_for(jc_class *anno) {
  for (int32_t i = 0; i < g_type_count; i++) {
    if (class_ptr_eq(g_types[i].anno, anno)) return &g_types[i];
  }
  return NULL;
}

static const jc_anno_type *anno_type_for_impl(jc_class *impl) {
  for (int32_t i = 0; i < g_type_count; i++) {
    if (class_ptr_eq(g_types[i].impl, impl)) return &g_types[i];
  }
  return NULL;
}

static int anno_is_inherited(jc_class *anno) {
  const jc_anno_type *t = anno_type_for(anno);
  return t != NULL && (t->flags & 1) != 0;
}

static int entry_is_inheritable(jc_class *anno) {
  if (anno_is_inherited(anno)) return 1;
  for (int32_t i = 0; i < g_type_count; i++) {
    if (class_ptr_eq(g_types[i].container, anno) && (g_types[i].flags & 1) != 0) return 1;
  }
  return 0;
}

static int str_eq(const char *a, const char *b) {
  if (a == NULL || b == NULL) return a == b;
  return strcmp(a, b) == 0;
}

static int owner_match(jc_class *decl, int64_t owner) {
  if ((int64_t)(intptr_t)decl == owner) return 1;
  if (decl == NULL || owner == 0) return 0;
  return jc_class_canonical((jc_class *)(intptr_t)owner) == decl;
}

static int decl_match(const jc_annotation_entry *e, int32_t kind, int64_t owner,
                      const char *member, const char *desc) {
  if (e->retention != 2 || e->target != -1) return 0;
  if (e->kind != kind) return 0;
  if (!owner_match(e->owner, owner)) return 0;
  if (!str_eq(e->member, member)) return 0;
  return str_eq(e->desc, desc);
}

static int type_match(const jc_annotation_entry *e, int64_t owner, const char *member,
                      const char *desc, int32_t target, int32_t index,
                      const uint8_t *path, int32_t path_len) {
  if (e->retention != 2 || e->target != target || e->index != index) return 0;
  if (!owner_match(e->owner, owner)) return 0;
  if (!str_eq(e->member, member)) return 0;
  if (!str_eq(e->desc, desc)) return 0;
  if (e->path_len != path_len) return 0;
  if (path_len > 0) {
    if (e->path == NULL || path == NULL) return 0;
    if (memcmp(e->path, path, (size_t)path_len) != 0) return 0;
  }
  return 1;
}

typedef struct anno_buf {
  int64_t *v;
  int32_t n;
  int32_t cap;
} anno_buf;

static void buf_push(anno_buf *b, int64_t v) {
  if (b->n == b->cap) {
    int32_t nc = b->cap ? b->cap * 2 : 4;
    int64_t *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (b->n > 0) memcpy(nv, b->v, sizeof(int64_t) * (size_t)b->n);
    b->v = nv;
    b->cap = nc;
  }
  b->v[b->n++] = v;
}

static int64_t make_array(const char *arr_cls_name, anno_buf *b) {
  jc_class *arrk = arr_cls_name ? jc_class_for_name(arr_cls_name) : NULL;
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/annotation/Annotation;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, b->n, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < b->n; i++) slots[i] = b->v[i];
  return (int64_t)(intptr_t)a;
}

static const jc_anno_elem *container_value_elem(const jc_anno_type *ct, jc_class *anno) {
  if (ct == NULL || ct->elem_count <= 0) return NULL;
  for (int32_t i = 0; i < ct->elem_count; i++) {
    if (strcmp(ct->elems[i].name, "value") == 0) return &ct->elems[i];
  }
  if (anno != NULL) {
    char want[512];
    snprintf(want, sizeof want, "[L%s;", anno->name);
    for (int32_t i = 0; i < ct->elem_count; i++) {
      if (strcmp(ct->elems[i].desc, want) == 0) return &ct->elems[i];
    }
  }
  return NULL;
}

static void append_container(int64_t obj, const jc_anno_type *ct, jc_class *target, anno_buf *out) {
  const jc_anno_elem *el = container_value_elem(ct, target);
  if (el == NULL || obj == 0) return;
  int64_t arr = *(int64_t *)((char *)(intptr_t)obj + el->offset);
  if (arr == 0) return;
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) buf_push(out, slots[i]);
}

static void collect_by_type_entry(const jc_annotation_entry *e, jc_class *target,
                                  anno_buf *out) {
  if (class_ptr_eq(e->anno, target)) {
    buf_push(out, e->factory());
    return;
  }
  const jc_anno_type *target_meta = anno_type_for(target);
  if (target_meta != NULL && class_ptr_eq(target_meta->container, e->anno)) {
    const jc_anno_type *ct = anno_type_for(e->anno);
    if (ct != NULL) append_container(e->factory(), ct, target, out);
  }
}

static int64_t annotation_array_name(jc_class *anno, char *buf, size_t cap) {
  if (anno != NULL && anno->name != NULL) {
    snprintf(buf, cap, "[L%s;", anno->name);
    if (jc_class_for_name(buf) != NULL) return 1;
    if (jc_intern_array_class(buf) != NULL) return 1;
  }
  buf[0] = 0;
  return 0;
}

/* ------------------------------------------------------- class annotations */

int64_t jc_class_getAnnotation(int64_t cls, int64_t anno) {
  if (cls == 0 || anno == 0) jc_throw_null();
  for (jc_class *c = (jc_class *)(intptr_t)cls; c != NULL; c = c->super) {
    for (int32_t i = 0; i < g_count; i++) {
      const jc_annotation_entry *e = &g_annos[i];
      if (!decl_match(e, 0, (int64_t)(intptr_t)c, NULL, NULL)) continue;
      if (anno_ptr_eq(e->anno, anno)) return e->factory();
    }
    if (!anno_is_inherited((jc_class *)(intptr_t)anno)) break;
  }
  return 0;
}

int32_t jc_class_isAnnotationPresent(int64_t cls, int64_t anno) {
  return jc_class_getAnnotation(cls, anno) != 0;
}

int64_t jc_class_getDeclaredAnnotations(int64_t cls) {
  if (cls == 0) return 0;
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (decl_match(e, 0, cls, NULL, NULL)) buf_push(&b, e->factory());
  }
  return make_array("[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_class_getAnnotations(int64_t cls) {
  if (cls == 0) return 0;
  anno_buf b = {0};
  int32_t cap = g_count > 0 ? g_count : 1;
  jc_class **seen = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)cap);
  int32_t seen_n = 0;
  for (jc_class *c = (jc_class *)(intptr_t)cls; c != NULL; c = c->super) {
    for (int32_t i = 0; i < g_count; i++) {
      const jc_annotation_entry *e = &g_annos[i];
      if (!decl_match(e, 0, (int64_t)(intptr_t)c, NULL, NULL)) continue;
      if (c != (jc_class *)(intptr_t)cls && !entry_is_inheritable(e->anno)) continue;
      int have = 0;
      for (int32_t j = 0; j < seen_n; j++) {
        if (seen[j] == e->anno) {
          have = 1;
          break;
        }
      }
      if (have) continue;
      if (seen_n < cap) seen[seen_n++] = e->anno;
      buf_push(&b, e->factory());
    }
  }
  return make_array("[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_class_getDeclaredAnnotation(int64_t cls, int64_t anno) {
  if (cls == 0 || anno == 0) jc_throw_null();
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!decl_match(e, 0, cls, NULL, NULL)) continue;
    if (anno_ptr_eq(e->anno, anno)) return e->factory();
  }
  return 0;
}

int64_t jc_class_getDeclaredAnnotationsByType(int64_t cls, int64_t anno) {
  if (cls == 0 || anno == 0) jc_throw_null();
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!decl_match(e, 0, cls, NULL, NULL)) continue;
    collect_by_type_entry(e, jc_class_canonical((jc_class *)(intptr_t)anno), &b);
  }
  char arr[512];
  annotation_array_name((jc_class *)(intptr_t)anno, arr, sizeof arr);
  return make_array(arr[0] ? arr : "[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_class_getAnnotationsByType(int64_t cls, int64_t anno) {
  if (cls == 0 || anno == 0) jc_throw_null();
  jc_class *target = jc_class_canonical((jc_class *)(intptr_t)anno);
  anno_buf b = {0};
  for (jc_class *c = (jc_class *)(intptr_t)cls; c != NULL; c = c->super) {
    for (int32_t i = 0; i < g_count; i++) {
      const jc_annotation_entry *e = &g_annos[i];
      if (!decl_match(e, 0, (int64_t)(intptr_t)c, NULL, NULL)) continue;
      collect_by_type_entry(e, target, &b);
    }
    if (b.n > 0) break;
    if (!anno_is_inherited(target)) break;
  }
  char arr[512];
  annotation_array_name(target, arr, sizeof arr);
  return make_array(arr[0] ? arr : "[Ljava/lang/annotation/Annotation;", &b);
}

/* ------------------------------------------------------ member annotations */

static int64_t member_annotation(int64_t member, int64_t anno) {
  if (member == 0 || anno == 0) jc_throw_null();
  int32_t kind = jc_member_kind(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  int64_t owner = jc_member_class(member);
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!decl_match(e, kind, owner, name, desc)) continue;
    if (anno_ptr_eq(e->anno, anno)) return e->factory();
  }
  return 0;
}

int64_t jc_member_getAnnotation(int64_t member, int64_t anno) {
  return member_annotation(member, anno);
}

int64_t jc_member_getDeclaredAnnotation(int64_t member, int64_t anno) {
  return member_annotation(member, anno);
}

int32_t jc_member_isAnnotationPresent(int64_t member, int64_t anno) {
  return member_annotation(member, anno) != 0;
}

static int64_t member_annotation_list(int64_t member) {
  if (member == 0) return 0;
  int32_t kind = jc_member_kind(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  int64_t owner = jc_member_class(member);
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (decl_match(e, kind, owner, name, desc)) buf_push(&b, e->factory());
  }
  return make_array("[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_member_getAnnotations(int64_t member) {
  return member_annotation_list(member);
}

static int64_t member_by_type(int64_t member, int64_t anno) {
  if (member == 0 || anno == 0) jc_throw_null();
  int32_t kind = jc_member_kind(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  int64_t owner = jc_member_class(member);
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!decl_match(e, kind, owner, name, desc)) continue;
    collect_by_type_entry(e, jc_class_canonical((jc_class *)(intptr_t)anno), &b);
  }
  char arr[512];
  annotation_array_name((jc_class *)(intptr_t)anno, arr, sizeof arr);
  return make_array(arr[0] ? arr : "[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_member_getAnnotationsByType(int64_t member, int64_t anno) {
  return member_by_type(member, anno);
}

int64_t jc_member_getDeclaredAnnotationsByType(int64_t member, int64_t anno) {
  return member_by_type(member, anno);
}

static int decl_match_ex(const jc_annotation_entry *e, int32_t kind, int64_t owner,
                         const char *member, const char *desc, int32_t index) {
  if (e->retention != 2 || e->target != -1 || e->kind != kind) return 0;
  if (!owner_match(e->owner, owner)) return 0;
  if (!str_eq(e->member, member)) return 0;
  if (!str_eq(e->desc, desc)) return 0;
  if (kind == 4 && e->index != index) return 0;
  return 1;
}

static int64_t ex_get_annotation(int32_t kind, int64_t owner, const char *member,
                                 const char *desc, int32_t index, int64_t anno) {
  if (owner == 0 || anno == 0) jc_throw_null();
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!decl_match_ex(e, kind, owner, member, desc, index)) continue;
    if (anno_ptr_eq(e->anno, anno)) return e->factory();
  }
  return 0;
}

static int64_t ex_annotation_list(int32_t kind, int64_t owner, const char *member,
                                  const char *desc, int32_t index) {
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (decl_match_ex(e, kind, owner, member, desc, index)) buf_push(&b, e->factory());
  }
  return make_array("[Ljava/lang/annotation/Annotation;", &b);
}

static int64_t ex_by_type(int32_t kind, int64_t owner, const char *member,
                          const char *desc, int32_t index, int64_t anno) {
  if (owner == 0 || anno == 0) jc_throw_null();
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!decl_match_ex(e, kind, owner, member, desc, index)) continue;
    collect_by_type_entry(e, jc_class_canonical((jc_class *)(intptr_t)anno), &b);
  }
  char arr[512];
  annotation_array_name((jc_class *)(intptr_t)anno, arr, sizeof arr);
  return make_array(arr[0] ? arr : "[Ljava/lang/annotation/Annotation;", &b);
}

static int64_t component_annotation(int64_t rc, int64_t anno) {
  jc_record_component_impl *c = (jc_record_component_impl *)(intptr_t)rc;
  if (c == 0) return 0;
  return ex_get_annotation(3, (int64_t)(intptr_t)c->owner, c->name, c->desc, 0, anno);
}

static int64_t component_annotation_list(int64_t rc) {
  jc_record_component_impl *c = (jc_record_component_impl *)(intptr_t)rc;
  if (c == 0) return 0;
  return ex_annotation_list(3, (int64_t)(intptr_t)c->owner, c->name, c->desc, 0);
}

static int64_t component_by_type(int64_t rc, int64_t anno) {
  jc_record_component_impl *c = (jc_record_component_impl *)(intptr_t)rc;
  if (c == 0) return 0;
  return ex_by_type(3, (int64_t)(intptr_t)c->owner, c->name, c->desc, 0, anno);
}

static int64_t parameter_annotation(int64_t param, int64_t anno) {
  jc_parameter_impl *p = (jc_parameter_impl *)(intptr_t)param;
  if (p == 0 || p->member == 0) return 0;
  return ex_get_annotation(4, jc_member_class(p->member), jc_member_name_c(p->member),
                           jc_member_desc_c(p->member), p->index, anno);
}

static int64_t parameter_annotation_list(int64_t param) {
  jc_parameter_impl *p = (jc_parameter_impl *)(intptr_t)param;
  if (p == 0 || p->member == 0) return 0;
  return ex_annotation_list(4, jc_member_class(p->member), jc_member_name_c(p->member),
                            jc_member_desc_c(p->member), p->index);
}

static int64_t parameter_by_type(int64_t param, int64_t anno) {
  jc_parameter_impl *p = (jc_parameter_impl *)(intptr_t)param;
  if (p == 0 || p->member == 0) return 0;
  return ex_by_type(4, jc_member_class(p->member), jc_member_name_c(p->member),
                    jc_member_desc_c(p->member), p->index, anno);
}

int64_t jc_reflect_member_getParameterAnnotations(int64_t member) {
  if (member == 0) jc_throw_null();
  int32_t count = jc_reflect_member_param_count(member);
  int64_t owner = jc_member_class(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  anno_buf outer = {0};
  for (int32_t i = 0; i < count; i++) {
    anno_buf inner = {0};
    for (int32_t j = 0; j < g_count; j++) {
      const jc_annotation_entry *e = &g_annos[j];
      if (decl_match_ex(e, 4, owner, name, desc, i)) buf_push(&inner, e->factory());
    }
    buf_push(&outer, make_array("[Ljava/lang/annotation/Annotation;", &inner));
  }
  return make_array("[[Ljava/lang/annotation/Annotation;", &outer);
}

/* --------------------------------------------------------- type metadata */

static const jc_annotated_root *find_root(int64_t owner, const char *member, const char *desc,
                                          int32_t context, int32_t index) {
  for (int32_t i = 0; i < g_root_count; i++) {
    const jc_annotated_root *r = &g_roots[i];
    if (!owner_match(r->owner, owner)) continue;
    if (!str_eq(r->member, member) || !str_eq(r->desc, desc)) continue;
    if (r->context != context || r->index != index) continue;
    return r;
  }
  return NULL;
}

static jc_class *anno_class_for_desc(const char *d) {
  if (d == NULL || *d == 0) return NULL;
  if (*d == 'L') {
    char buf[512];
    size_t n = 0;
    d++;
    while (*d != 0 && *d != ';' && n + 1 < sizeof buf) buf[n++] = *d++;
    buf[n] = 0;
    return jc_class_for_name(buf);
  }
  if (*d == '[') return jc_class_for_name(d);
  switch (*d) {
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

static int64_t make_annotated_from_key(const jc_type_node *nodes, int32_t node_index,
                                       int64_t owner, const char *member, const char *desc,
                                       int32_t context, int32_t index,
                                       const uint8_t *path, int32_t path_len) {
  const jc_type_node *node = &nodes[node_index];
  const char *cls_name = "jc/AnnotatedTypeImpl";
  if (node->kind == 1) cls_name = "jc/AnnotatedArrayTypeImpl";
  else if (node->kind == 2) cls_name = "jc/AnnotatedParameterizedTypeImpl";
  else if (node->kind == 3) cls_name = "jc/AnnotatedTypeVariableImpl";
  else if (node->kind == 4) cls_name = "jc/AnnotatedWildcardTypeImpl";
  jc_class *k = jc_class_for_name(cls_name);
  if (k == NULL) k = jc_class_for_name("jc/AnnotatedTypeImpl");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_annotated_impl *o = (jc_annotated_impl *)jc_alloc(k);
  o->nodes = nodes;
  o->node_index = node_index;
  o->context = context;
  o->owner = owner;
  o->member = member;
  o->desc = desc;
  o->index = index;
  o->path_len = path_len;
  if (path_len > 0 && path != NULL) {
    uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)path_len);
    memcpy(copy, path, (size_t)path_len);
    o->path = copy;
  } else {
    o->path = NULL;
  }
  return (int64_t)(intptr_t)o;
}

static const jc_type_node g_object_node = {
  0, 0, "java/lang/Object", "Ljava/lang/Object;", NULL, -1, -1, 0, 0, 0, 0
};

/* Number of enclosing-class INNER_TYPE steps for a class/parameterized node. */
static int type_node_inner_depth(const jc_type_node *nodes, int32_t idx) {
  int depth = 0;
  while (nodes != NULL && idx >= 0) {
    const jc_type_node *n = &nodes[idx];
    if ((n->kind != 0 && n->kind != 2) || n->owner < 0) break;
    depth++;
    idx = n->owner;
  }
  return depth;
}

/* Build an AnnotatedType for node_index whose JVMS type_path starts with the
 * given prefix (array/wildcard/type-argument steps) followed by INNER_TYPE
 * steps for enclosing class layers. */
static int64_t make_annotated_prefixed(const jc_type_node *nodes, int32_t node_index,
                                       int64_t owner, const char *member, const char *desc,
                                       int32_t context, int32_t index,
                                       const uint8_t *prefix, int32_t prefix_len) {
  if (nodes == NULL || node_index < 0) return 0;
  int depth = type_node_inner_depth(nodes, node_index);
  int32_t len = prefix_len + depth * 2;
  uint8_t *p = NULL;
  if (len > 0) {
    p = (uint8_t *)GC_MALLOC((size_t)len);
    if (prefix_len > 0 && prefix != NULL) memcpy(p, prefix, (size_t)prefix_len);
    for (int i = 0; i < depth; i++) {
      p[prefix_len + i * 2] = 1;     /* INNER_TYPE */
      p[prefix_len + i * 2 + 1] = 0;
    }
  }
  return make_annotated_from_key(nodes, node_index, owner, member, desc, context, index, p, len);
}

static int64_t make_annotated_from_root(const jc_annotated_root *r) {
  if (r == NULL || r->nodes == NULL) return 0;
  return make_annotated_prefixed(r->nodes, 0, (int64_t)(intptr_t)r->owner,
                                 r->member, r->desc, r->context, r->index, NULL, 0);
}

static int64_t annotated_child(jc_annotated_impl *o, int32_t child_index, uint8_t path_kind,
                               uint8_t path_index) {
  if (o == NULL || child_index < 0) return 0;
  int32_t len = o->path_len + 2;
  uint8_t *p = (uint8_t *)GC_MALLOC((size_t)len);
  if (o->path_len > 0 && o->path != NULL) memcpy(p, o->path, (size_t)o->path_len);
  p[o->path_len] = path_kind;
  p[o->path_len + 1] = path_index;
  return make_annotated_prefixed(o->nodes, child_index, o->owner, o->member, o->desc,
                                 o->context, o->index, p, len);
}

static int64_t make_type_from_node(const jc_type_node *nodes, int32_t node_index,
                                   int64_t owner, const char *member, const char *desc,
                                   int32_t context);

static int type_is_generic(const jc_type_node *nodes, int32_t node_index) {
  if (nodes == NULL || node_index < 0) return 0;
  const jc_type_node *n = &nodes[node_index];
  if (n->kind == 2 || n->kind == 3 || n->kind == 4) return 1;
  if (n->kind == 1) return type_is_generic(nodes, n->comp);
  return 0;
}

static int64_t make_type_mirror(const char *cls_name, const jc_type_node *nodes, int32_t node_index,
                                int64_t owner, const char *member, const char *desc,
                                int32_t context) {
  jc_class *k = jc_class_for_name(cls_name);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_type_impl *o = (jc_type_impl *)jc_alloc(k);
  o->nodes = nodes;
  o->node_index = node_index;
  o->_pad = 0;
  o->owner = owner;
  o->member = member;
  o->desc = desc;
  o->context = context;
  o->_pad2 = 0;
  return (int64_t)(intptr_t)o;
}

static int64_t make_type_from_node(const jc_type_node *nodes, int32_t node_index,
                                   int64_t owner, const char *member, const char *desc,
                                   int32_t context) {
  if (nodes == NULL || node_index < 0) return 0;
  const jc_type_node *n = &nodes[node_index];
  if (n->kind == 2)
    return make_type_mirror("jc/ParameterizedTypeImpl", nodes, node_index, owner, member, desc, context);
  if (n->kind == 3)
    return make_type_mirror("jc/TypeVariableImpl", nodes, node_index, owner, member, desc, context);
  if (n->kind == 4)
    return make_type_mirror("jc/WildcardTypeImpl", nodes, node_index, owner, member, desc, context);
  if (n->kind == 1 && type_is_generic(nodes, node_index))
    return make_type_mirror("jc/GenericArrayTypeImpl", nodes, node_index, owner, member, desc, context);
  return (int64_t)(intptr_t)anno_class_for_desc(n->desc);
}

/* ---------------------------------------------- annotated type reflection */

static int64_t annotated_impl_or_throw(int64_t at) {
  if (at == 0) {
    jc_throw_null();
    return 0;
  }
  return at;
}

static int64_t annotated_lookup(int64_t at, int64_t anno) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  if (anno == 0) jc_throw_null();
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!type_match(e, o->owner, o->member, o->desc, o->context, o->index, o->path, o->path_len))
      continue;
    if (anno_ptr_eq(e->anno, anno)) return e->factory();
  }
  return 0;
}

static int64_t annotated_list(jc_annotated_impl *o) {
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (type_match(e, o->owner, o->member, o->desc, o->context, o->index, o->path, o->path_len))
      buf_push(&b, e->factory());
  }
  return make_array("[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_annotated_type_getAnnotation(int64_t at, int64_t anno) {
  int64_t r = annotated_lookup(at, anno);
  return r;
}

int64_t jc_annotated_type_getDeclaredAnnotation(int64_t at, int64_t anno) {
  return annotated_lookup(at, anno);
}

int32_t jc_annotated_type_isAnnotationPresent(int64_t at, int64_t anno) {
  return annotated_lookup(at, anno) != 0;
}

int64_t jc_annotated_type_getAnnotations(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  int64_t r = annotated_list(o);
  return r;
}

static int64_t annotated_by_type(int64_t at, int64_t anno) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  if (anno == 0) jc_throw_null();
  anno_buf b = {0};
  for (int32_t i = 0; i < g_count; i++) {
    const jc_annotation_entry *e = &g_annos[i];
    if (!type_match(e, o->owner, o->member, o->desc, o->context, o->index, o->path, o->path_len))
      continue;
    collect_by_type_entry(e, jc_class_canonical((jc_class *)(intptr_t)anno), &b);
  }
  char arr[512];
  annotation_array_name((jc_class *)(intptr_t)anno, arr, sizeof arr);
  return make_array(arr[0] ? arr : "[Ljava/lang/annotation/Annotation;", &b);
}

int64_t jc_annotated_type_getAnnotationsByType(int64_t at, int64_t anno) {
  return annotated_by_type(at, anno);
}

int64_t jc_annotated_type_getDeclaredAnnotationsByType(int64_t at, int64_t anno) {
  return annotated_by_type(at, anno);
}

int64_t jc_annotated_type_getType(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  return make_type_from_node(o->nodes, o->node_index, o->owner, o->member, o->desc, o->context);
}

int64_t jc_annotated_array_getComponent(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 1 || n->comp < 0) return 0;
  return annotated_child(o, n->comp, 0, 0);
}

int64_t jc_annotated_param_getArgs(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  const jc_type_node *n = &o->nodes[o->node_index];
  anno_buf b = {0};
  if (n->kind == 2 && n->edges != NULL) {
    for (int32_t i = 0; i < n->arg_count; i++) {
      int32_t child = n->edges[n->arg_start + i];
      buf_push(&b, annotated_child(o, child, 3, (uint8_t)i));
    }
  }
  return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
}

static int64_t annotated_owner_of(jc_annotated_impl *o) {
  if (o == NULL || o->nodes == NULL) return 0;
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 0 && n->kind != 2) return 0;
  int32_t idx = -1;
  int trim_inner = 0;
  if (n->owner >= 0) {
    idx = n->owner;
    trim_inner = 1;
  } else if (n->comp >= 0) {
    idx = n->comp;
  } else {
    return 0;
  }
  const uint8_t *path = o->path;
  int32_t len = o->path_len;
  if (trim_inner) {
    if (len >= 2 && path != NULL && path[len - 2] == 1 && path[len - 1] == 0)
      len -= 2;
  } else {
    // Lexical/static enclosing links do not participate in JVMS type_path
    // steps. Use an unmatched marker so annotations on the nested type do not
    // leak onto its enclosing owner types.
    uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)len + 2);
    if (len > 0 && path != NULL) memcpy(buf, path, (size_t)len);
    buf[len] = 0xFF;
    buf[len + 1] = 0xFF;
    path = buf;
    len += 2;
  }
  return make_annotated_from_key(o->nodes, idx, o->owner, o->member, o->desc,
                                 o->context, o->index, path, len);
}

int64_t jc_annotated_param_getOwner(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 2) return 0;
  return annotated_owner_of(o);
}

int64_t jc_annotated_type_getOwner(int64_t at) {
  if (at == 0) return 0;
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)at;
  return annotated_owner_of(o);
}

static int64_t annotated_object_bound(jc_annotated_impl *o, int wildcard_step) {
  const uint8_t *p = NULL;
  int32_t len = 0;
  if (wildcard_step) {
    uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)o->path_len + 2);
    if (o->path_len > 0 && o->path != NULL) memcpy(buf, o->path, (size_t)o->path_len);
    buf[o->path_len] = 2; /* WILDCARD_BOUND */
    buf[o->path_len + 1] = 0;
    p = buf;
    len = o->path_len + 2;
  }
  return make_annotated_from_key(&g_object_node, 0, o->owner, o->member, o->desc,
                                 o->context, o->index, p, len);
}

static int64_t annotated_bounds_array(jc_annotated_impl *o, const jc_type_node *n, int use_bound) {
  anno_buf b = {0};
  if (n->edges != NULL && n->bound_count > 0) {
    for (int32_t i = 0; i < n->bound_count; i++) {
      if (use_bound == 2) continue;
      int32_t child = n->edges[n->bound_start + i];
      if (n->kind == 3 && n->owner > 0) {
        // Type parameter declaration bound: javac stores annotations with
        // target 0x11 (class) / 0x12 (method) and type_path relative to the
        // bound type itself rather than to this usage site.
        int64_t owner = o->owner;
        const char *member = o->member;
        const char *desc = o->desc;
        int32_t ctx = 0x11;
        if (n->owner == 2) {
          ctx = 0x12;
        } else {
          member = NULL;
          desc = NULL;
        }
        int32_t idx = (int32_t)((uint32_t)n->comp << 8) | (i + n->flags);
        buf_push(&b, make_annotated_from_key(o->nodes, child, owner, member, desc,
                                             ctx, idx, NULL, 0));
      } else {
        buf_push(&b, annotated_child(o, child, 2, 0));
      }
    }
  } else if (use_bound != 2) {
    // Unbounded wildcard/type variable bounds are Object. Wildcard implicit
    // bounds carry the WILDCARD_BOUND step so they do not inherit annotations
    // attached to the wildcard itself.
    if (n->kind == 4) {
      buf_push(&b, annotated_object_bound(o, 1));
    } else {
      buf_push(&b, make_annotated_from_key(&g_object_node, 0, o->owner, o->member, o->desc,
                                           o->context, o->index, NULL, 0));
    }
  }
  return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
}

int64_t jc_annotated_typevar_getBounds(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 3) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  }
  return annotated_bounds_array(o, n, 0);
}

int64_t jc_annotated_wildcard_getLower(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 4 || !(n->flags & 1)) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  }
  return annotated_bounds_array(o, n, 0);
}

int64_t jc_annotated_wildcard_getUpper(int64_t at) {
  jc_annotated_impl *o = (jc_annotated_impl *)(intptr_t)annotated_impl_or_throw(at);
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 4) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  }
  if (n->flags & 1) {
    anno_buf b = {0};
    buf_push(&b, annotated_object_bound(o, 1));
    return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  }
  return annotated_bounds_array(o, n, 0);
}

/* ----------------------------------------------------------- type mirrors */

static void fmt_append(char *buf, size_t cap, size_t *pos, const char *s) {
  if (s == NULL) return;
  for (size_t i = 0; s[i] && *pos + 1 < cap; i++) buf[(*pos)++] = s[i];
}

static void format_type_node(const jc_type_node *nodes, int32_t idx, char *buf, size_t cap,
                             size_t *pos);

static void fmt_dotted_name(const char *s, int nested, char *buf, size_t cap, size_t *pos) {
  if (s == NULL) return;
  if (nested) {
    const char *d = strrchr(s, '$');
    if (d != NULL) s = d + 1;
  }
  for (size_t i = 0; s[i] && *pos + 1 < cap; i++) buf[(*pos)++] = s[i] == '/' ? '.' : s[i];
}

static void format_type_node(const jc_type_node *nodes, int32_t idx, char *buf, size_t cap,
                             size_t *pos) {
  if (nodes == NULL || idx < 0) return;
  const jc_type_node *n = &nodes[idx];
  if (n->kind == 0) {
    fmt_dotted_name(n->name, 0, buf, cap, pos);
  } else if (n->kind == 1) {
    if (n->comp >= 0) format_type_node(nodes, n->comp, buf, cap, pos);
    fmt_append(buf, cap, pos, "[]");
  } else if (n->kind == 2) {
    if (n->owner >= 0) {
      format_type_node(nodes, n->owner, buf, cap, pos);
      fmt_append(buf, cap, pos, "$");
      fmt_dotted_name(n->name, 1, buf, cap, pos);
    } else {
      fmt_dotted_name(n->name, 0, buf, cap, pos);
    }
    if (n->edges != NULL && n->arg_count > 0) {
      fmt_append(buf, cap, pos, "<");
      for (int32_t i = 0; i < n->arg_count; i++) {
        if (i > 0) fmt_append(buf, cap, pos, ", ");
        format_type_node(nodes, n->edges[n->arg_start + i], buf, cap, pos);
      }
      fmt_append(buf, cap, pos, ">");
    }
  } else if (n->kind == 3) {
    fmt_append(buf, cap, pos, n->name ? n->name : "T");
  } else if (n->kind == 4) {
    fmt_append(buf, cap, pos, "?");
    if (n->edges != NULL && n->bound_count > 0) {
      fmt_append(buf, cap, pos, (n->flags & 1) ? " super " : " extends ");
      format_type_node(nodes, n->edges[n->bound_start], buf, cap, pos);
    }
  }
  if (*pos >= cap) *pos = cap - 1;
  buf[*pos] = 0;
}

static int64_t class_type_name(jc_class *k) {
  if (k == NULL) return 0;
  const char *hd = jc_dynamic_hidden_display_name(k);
  if (hd != NULL) return jc_string_from_utf8(hd, (int32_t)strlen(hd));
  const char *name = k->name ? k->name : "";
  if (name[0] != '[') {
    char buf[512];
    size_t n = 0;
    for (size_t i = 0; name[i] && n + 1 < sizeof buf; i++) buf[n++] = name[i] == '/' ? '.' : name[i];
    return jc_string_from_utf8(buf, (int32_t)n);
  }
  int dims = 0;
  while (name[dims] == '[') dims++;
  const char *base = name + dims;
  char core[256];
  size_t cn = 0;
  if (*base == 'L') {
    base++;
    while (*base && *base != ';' && cn + 1 < sizeof core) {
      core[cn++] = *base == '/' ? '.' : *base;
      base++;
    }
  } else {
    switch (*base) {
      case 'Z': snprintf(core, sizeof core, "boolean"); break;
      case 'B': snprintf(core, sizeof core, "byte"); break;
      case 'C': snprintf(core, sizeof core, "char"); break;
      case 'S': snprintf(core, sizeof core, "short"); break;
      case 'I': snprintf(core, sizeof core, "int"); break;
      case 'J': snprintf(core, sizeof core, "long"); break;
      case 'F': snprintf(core, sizeof core, "float"); break;
      case 'D': snprintf(core, sizeof core, "double"); break;
      default: core[0] = 0; break;
    }
    cn = strlen(core);
  }
  char buf[512];
  memcpy(buf, core, cn);
  for (int i = 0; i < dims && cn + 2 < sizeof buf; i++) {
    buf[cn++] = '[';
    buf[cn++] = ']';
  }
  return jc_string_from_utf8(buf, (int32_t)cn);
}

/* Runtime type mirrors are the only objects whose generic metadata lives in
 * the jc_type_impl struct. Other compiled classes (for example Gson's own
 * ParameterizedTypeImpl/WildcardTypeImpl) implement java.lang.reflect.Type
 * themselves; interface calls lowered to the runtime intrinsics must
 * dispatch back to their compiled interface methods instead of casting them
 * to jc_type_impl. */
static int type_is_jc_mirror(int64_t t) {
  if (t == 0) return 1;
  jc_class *k = jc_class_of(t);
  if (k == NULL || k->name == NULL) return 0;
  return strcmp(k->name, "jc/ParameterizedTypeImpl") == 0 ||
         strcmp(k->name, "jc/GenericArrayTypeImpl") == 0 ||
         strcmp(k->name, "jc/WildcardTypeImpl") == 0 ||
         strcmp(k->name, "jc/TypeVariableImpl") == 0;
}

static int64_t type_iface_call0(int64_t recv, const char *iface_name,
                                const char *name, const char *desc) {
  jc_class *k = jc_class_of(recv);
  jc_class *iface = jc_class_for_name(iface_name);
  void *fn = jc_itab_lookup(k, iface, name, desc);
  return ((int64_t (*)(int64_t))fn)(recv);
}

static int64_t type_iface_call1(int64_t recv, const char *iface_name,
                                const char *name, const char *desc, int64_t arg) {
  jc_class *k = jc_class_of(recv);
  jc_class *iface = jc_class_for_name(iface_name);
  void *fn = jc_itab_lookup(k, iface, name, desc);
  return ((int64_t (*)(int64_t, int64_t))fn)(recv, arg);
}

static int64_t type_name_string(int64_t t) {
  if (t == 0) return 0;
  if (jc_is_class_object(t)) return class_type_name((jc_class *)(intptr_t)t);
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  char buf[2048];
  size_t pos = 0;
  buf[0] = 0;
  if (o->nodes == NULL) return jc_string_from_utf8("", 0);
  format_type_node(o->nodes, o->node_index, buf, sizeof buf, &pos);
  return jc_string_from_utf8(buf, (int32_t)pos);
}

int64_t jc_type_getTypeName(int64_t t) {
  if (t != 0 && !jc_is_class_object(t) && !type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/Type", "getTypeName", "()Ljava/lang/String;");
  return type_name_string(t);
}

int64_t jc_type_toString(int64_t t) {
  if (t != 0 && !jc_is_class_object(t) && !type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/Type", "toString", "()Ljava/lang/String;");
  if (jc_is_class_object(t)) return jc_obj_toString(t);
  return type_name_string(t);
}

static int64_t type_bounds_array(jc_type_impl *o, const jc_type_node *n,
                                 int include_bounds, int lower_only, int upper_only) {
  anno_buf b = {0};
  if (include_bounds && n->edges != NULL && n->bound_count > 0) {
    for (int32_t i = 0; i < n->bound_count; i++) {
      if (lower_only && !(n->flags & 1)) continue;
      if (upper_only && (n->flags & 1)) continue;
      buf_push(&b, make_type_from_node(o->nodes, n->edges[n->bound_start + i],
                                       o->owner, o->member, o->desc, o->context));
    }
  }
  if (b.n == 0 && !lower_only) {
    buf_push(&b, make_type_from_node(&g_object_node, 0, o->owner, o->member, o->desc, o->context));
  }
  return make_array("[Ljava/lang/reflect/Type;", &b);
}

int64_t jc_parameterized_getActualTypeArguments(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/ParameterizedType", "getActualTypeArguments", "()[Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  anno_buf b = {0};
  if (n->kind == 2 && n->edges != NULL) {
    for (int32_t i = 0; i < n->arg_count; i++) {
      buf_push(&b, make_type_from_node(o->nodes, n->edges[n->arg_start + i],
                                       o->owner, o->member, o->desc, o->context));
    }
  }
  return make_array("[Ljava/lang/reflect/Type;", &b);
}

int64_t jc_parameterized_getRawType(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/ParameterizedType", "getRawType", "()Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  return (int64_t)(intptr_t)anno_class_for_desc(n->desc);
}

int64_t jc_parameterized_getOwnerType(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/ParameterizedType", "getOwnerType", "()Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 2) return 0;
  if (n->owner >= 0)
    return make_type_from_node(o->nodes, n->owner, o->owner, o->member, o->desc, o->context);
  if (n->comp >= 0)
    return make_type_from_node(o->nodes, n->comp, o->owner, o->member, o->desc, o->context);
  return 0;
}

int64_t jc_generic_array_getComponentType(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/GenericArrayType", "getGenericComponentType", "()Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 1 || n->comp < 0) return 0;
  return make_type_from_node(o->nodes, n->comp, o->owner, o->member, o->desc, o->context);
}

int64_t jc_wildcard_getUpperBounds(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/WildcardType", "getUpperBounds", "()[Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 4) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/Type;", &b);
  }
  return type_bounds_array(o, n, 1, 0, 1);
}

int64_t jc_wildcard_getLowerBounds(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/WildcardType", "getLowerBounds", "()[Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 4 || !(n->flags & 1)) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/Type;", &b);
  }
  return type_bounds_array(o, n, 1, 1, 0);
}

int64_t jc_typevar_getName(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/TypeVariable", "getName", "()Ljava/lang/String;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  const char *s = n->name ? n->name : "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

int64_t jc_typevar_getBounds(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/TypeVariable", "getBounds", "()[Ljava/lang/reflect/Type;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  const jc_type_node *n = &o->nodes[o->node_index];
  anno_buf b = {0};
  if (n->kind == 3 && n->edges != NULL) {
    for (int32_t i = 0; i < n->bound_count; i++)
      buf_push(&b, make_type_from_node(o->nodes, n->edges[n->bound_start + i],
                                       o->owner, o->member, o->desc, o->context));
  }
  if (b.n == 0)
    buf_push(&b, make_type_from_node(&g_object_node, 0, o->owner, o->member, o->desc, o->context));
  return make_array("[Ljava/lang/reflect/Type;", &b);
}

int64_t jc_typevar_getAnnotatedBounds(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/TypeVariable", "getAnnotatedBounds", "()[Ljava/lang/reflect/AnnotatedType;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  if (o->nodes == NULL || o->node_index < 0) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  }
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 3) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  }
  const jc_annotated_root *r = NULL;
  int32_t kind = n->owner;
  int32_t idx = n->comp;
  if (kind == 1) {
    r = find_root(o->owner, NULL, NULL, 0x00, idx);
  } else if (kind == 2) {
    r = find_root(o->owner, o->member, o->desc, 0x01, idx);
  }
  int64_t at = make_annotated_from_root(r);
  if (at == 0) {
    at = make_annotated_from_key(o->nodes, o->node_index, o->owner, o->member, o->desc,
                                 o->context, 0, NULL, 0);
  }
  return jc_annotated_typevar_getBounds(at);
}

int64_t jc_typevar_getGenericDeclaration(int64_t t) {
  if (t == 0) jc_throw_null();
  if (!type_is_jc_mirror(t))
    return type_iface_call0(t, "java/lang/reflect/TypeVariable", "getGenericDeclaration", "()Ljava/lang/reflect/GenericDeclaration;");
  jc_type_impl *o = (jc_type_impl *)(intptr_t)t;
  if (o->nodes == NULL || o->node_index < 0) return 0;
  const jc_type_node *n = &o->nodes[o->node_index];
  if (n->kind != 3) return 0;
  if (n->owner == 1) return o->owner;
  if (n->owner == 2 && o->owner != 0 && o->member != NULL && o->desc != NULL) {
    return jc_reflect_member_by_desc(o->owner, o->member, o->desc);
  }
  return 0;
}

int64_t jc_type_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int ac = jc_is_class_object(a);
  int bc = jc_is_class_object(b);
  if (ac || bc) return ac && bc && a == b;
  if (!type_is_jc_mirror(a))
    return (int32_t)type_iface_call1(a, "java/lang/reflect/Type", "equals", "(Ljava/lang/Object;)Z", b);
  if (!type_is_jc_mirror(b))
    return (int32_t)type_iface_call1(b, "java/lang/reflect/Type", "equals", "(Ljava/lang/Object;)Z", a);
  int64_t sa = type_name_string(a);
  int64_t sb = type_name_string(b);
  return sa != 0 && sb != 0 && jc_str_equals(sa, sb);
}

int32_t jc_type_hashCode(int64_t t) {
  if (t == 0) return 0;
  if (!jc_is_class_object(t) && !type_is_jc_mirror(t))
    return (int32_t)type_iface_call0(t, "java/lang/reflect/Type", "hashCode", "()I");
  int64_t s = type_name_string(t);
  if (s == 0) return 0;
  return jc_str_hashCode(s);
}

/* --------------------------------------------- element reflection entry points */

int64_t jc_class_getAnnotatedSuperclass(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (strcmp(k->name, "java/lang/Object") == 0) return 0;
  const jc_annotated_root *r = find_root(cls, NULL, NULL, 0x10, 65535);
  return make_annotated_from_root(r);
}

int64_t jc_class_getAnnotatedInterfaces(int64_t cls) {
  if (cls == 0) jc_throw_null();
  int32_t count = 0;
  int32_t maxIdx = -1;
  for (int32_t i = 0; i < g_root_count; i++) {
    const jc_annotated_root *r = &g_roots[i];
    if ((int64_t)(intptr_t)r->owner != cls) continue;
    if (r->member != NULL || r->desc != NULL) continue;
    if (r->context != 0x10 || r->index == 65535) continue;
    count++;
    if (r->index > maxIdx) maxIdx = r->index;
  }
  anno_buf b = {0};
  for (int32_t idx = 0; idx <= maxIdx; idx++) {
    const jc_annotated_root *r = find_root(cls, NULL, NULL, 0x10, idx);
    if (r != NULL) buf_push(&b, make_annotated_from_root(r));
  }
  (void)count;
  return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
}

int64_t jc_member_getAnnotatedType(int64_t member) {
  if (member == 0) jc_throw_null();
  const jc_annotated_root *r = find_root(jc_member_class(member), jc_member_name_c(member),
                                         jc_member_desc_c(member), 0x13, 0);
  return make_annotated_from_root(r);
}

int64_t jc_reflect_record_component_getAnnotatedType(int64_t rc) {
  if (rc == 0) jc_throw_null();
  jc_record_component_impl *c = (jc_record_component_impl *)(intptr_t)rc;
  if (c->owner == NULL) return 0;
  const jc_annotated_root *r = find_root((int64_t)(intptr_t)c->owner, c->name, c->desc,
                                         recordComponentContext, 0);
  return make_annotated_from_root(r);
}

int64_t jc_member_getAnnotatedReturnType(int64_t member) {
  if (member == 0) jc_throw_null();
  const jc_annotated_root *r = find_root(jc_member_class(member), jc_member_name_c(member),
                                         jc_member_desc_c(member), 0x14, 0);
  return make_annotated_from_root(r);
}

int64_t jc_member_getAnnotatedParameterTypes(int64_t member) {
  if (member == 0) jc_throw_null();
  int32_t n = jc_reflect_member_param_count(member);
  int64_t owner = jc_member_class(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  anno_buf b = {0};
  for (int32_t i = 0; i < n; i++) {
    const jc_annotated_root *r = find_root(owner, name, desc, 0x16, i);
    int64_t at = make_annotated_from_root(r);
    buf_push(&b, at);
  }
  int64_t z = make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
  return z;
}

int64_t jc_member_getAnnotatedReceiverType(int64_t member) {
  if (member == 0) jc_throw_null();
  if (jc_member_kind(member) == 2) return 0;
  if (jc_reflect_member_modifiers(member) & 0x0008) return 0;
  const jc_annotated_root *r = find_root(jc_member_class(member), jc_member_name_c(member),
                                         jc_member_desc_c(member), 0x15, 0);
  return make_annotated_from_root(r);
}

int64_t jc_member_getAnnotatedExceptionTypes(int64_t member) {
  if (member == 0) jc_throw_null();
  int64_t owner = jc_member_class(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  int32_t count = 0;
  for (int32_t i = 0; i < g_root_count; i++) {
    const jc_annotated_root *r = &g_roots[i];
    if (!owner_match(r->owner, owner)) continue;
    if (!str_eq(r->member, name) || !str_eq(r->desc, desc)) continue;
    if (r->context == 0x17) count++;
  }
  anno_buf b = {0};
  for (int32_t i = 0; i < count; i++) {
    const jc_annotated_root *r = find_root(owner, name, desc, 0x17, i);
    if (r != NULL) buf_push(&b, make_annotated_from_root(r));
  }
  return make_array("[Ljava/lang/reflect/AnnotatedType;", &b);
}


/* ----------------------------------------- generic reflection entry points */

static int64_t type_from_root(const jc_annotated_root *r) {
  if (r == NULL || r->nodes == NULL) return 0;
  return make_type_from_node(r->nodes, 0, (int64_t)(intptr_t)r->owner, r->member, r->desc, r->context);
}

int64_t jc_class_getGenericSuperclass(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY)
    return (int64_t)(intptr_t)jc_class_for_name("java/lang/Object");
  if (jc_class_isPrimitive(cls)) return 0;
  if (k->name != NULL && strcmp(k->name, "java/lang/Object") == 0) return 0;
  const jc_annotated_root *r = find_root(cls, NULL, NULL, 0x10, 65535);
  if (r == NULL) return 0;
  return type_from_root(r);
}

int64_t jc_class_getGenericInterfaces(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (jc_class_isPrimitive(cls)) {
    anno_buf b = {0};
    return make_array("[Ljava/lang/reflect/Type;", &b);
  }
  if (k->kind == JC_KIND_ARRAY) {
    anno_buf b = {0};
    jc_class *cloneable = jc_class_for_name("java/lang/Cloneable");
    jc_class *serializable = jc_class_for_name("java/io/Serializable");
    if (cloneable != NULL) buf_push(&b, (int64_t)(intptr_t)cloneable);
    if (serializable != NULL) buf_push(&b, (int64_t)(intptr_t)serializable);
    return make_array("[Ljava/lang/reflect/Type;", &b);
  }
  int32_t maxIdx = -1;
  for (int32_t i = 0; i < g_root_count; i++) {
    const jc_annotated_root *r = &g_roots[i];
    if ((int64_t)(intptr_t)r->owner != cls) continue;
    if (r->member != NULL || r->desc != NULL) continue;
    if (r->context != 0x10 || r->index == 65535) continue;
    if (r->index > maxIdx) maxIdx = r->index;
  }
  anno_buf b = {0};
  for (int32_t idx = 0; idx <= maxIdx; idx++) {
    const jc_annotated_root *r = find_root(cls, NULL, NULL, 0x10, idx);
    if (r != NULL) buf_push(&b, type_from_root(r));
  }
  return make_array("[Ljava/lang/reflect/Type;", &b);
}

static int64_t type_parameters_array(int64_t owner, const char *member, const char *desc,
                                     int32_t context) {
  int32_t maxIdx = -1;
  for (int32_t i = 0; i < g_root_count; i++) {
    const jc_annotated_root *r = &g_roots[i];
    if (!owner_match(r->owner, owner)) continue;
    if (!str_eq(r->member, member) || !str_eq(r->desc, desc)) continue;
    if (r->context != context) continue;
    if (r->index > maxIdx) maxIdx = r->index;
  }
  anno_buf b = {0};
  for (int32_t idx = 0; idx <= maxIdx; idx++) {
    const jc_annotated_root *r = find_root(owner, member, desc, context, idx);
    if (r != NULL) buf_push(&b, type_from_root(r));
  }
  return make_array("[Ljava/lang/reflect/TypeVariable;", &b);
}

int64_t jc_class_getTypeParameters(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return type_parameters_array(cls, NULL, NULL, 0x00);
}

int64_t jc_member_getTypeParameters(int64_t member) {
  if (member == 0) jc_throw_null();
  return type_parameters_array(jc_member_class(member), jc_member_name_c(member),
                               jc_member_desc_c(member), 0x01);
}

int64_t jc_generic_getTypeParameters(int64_t element) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getTypeParameters(element);
  return jc_member_getTypeParameters(element);
}

int64_t jc_reflect_record_component_getGenericType(int64_t rc) {
  if (rc == 0) jc_throw_null();
  jc_record_component_impl *c = (jc_record_component_impl *)(intptr_t)rc;
  if (c->owner == NULL) return 0;
  const jc_annotated_root *r = find_root((int64_t)(intptr_t)c->owner, c->name, c->desc,
                                         recordComponentContext, 0);
  if (r != NULL) return type_from_root(r);
  jc_class *k = anno_class_for_desc(c->desc);
  return k == NULL ? 0 : (int64_t)(intptr_t)k;
}

int64_t jc_member_getGenericType(int64_t member) {
  if (member == 0) jc_throw_null();
  const jc_annotated_root *r = find_root(jc_member_class(member), jc_member_name_c(member),
                                         jc_member_desc_c(member), 0x13, 0);
  if (r != NULL) return type_from_root(r);
  return jc_reflect_member_type(member);
}

int64_t jc_member_getGenericReturnType(int64_t member) {
  if (member == 0) jc_throw_null();
  const jc_annotated_root *r = find_root(jc_member_class(member), jc_member_name_c(member),
                                         jc_member_desc_c(member), 0x14, 0);
  if (r != NULL) return type_from_root(r);
  return jc_reflect_member_type(member);
}

int64_t jc_member_getGenericParameterTypes(int64_t member) {
  if (member == 0) jc_throw_null();
  int32_t n = jc_reflect_member_param_count(member);
  int64_t fallback = jc_reflect_member_params(member);
  jc_array *fa = (jc_array *)(intptr_t)fallback;
  int64_t owner = jc_member_class(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  anno_buf b = {0};
  for (int32_t i = 0; i < n; i++) {
    const jc_annotated_root *r = find_root(owner, name, desc, 0x16, i);
    if (r != NULL) {
      buf_push(&b, type_from_root(r));
    } else if (fa != NULL && i < fa->length) {
      buf_push(&b, *(int64_t *)(fa->data + (size_t)i * 8));
    } else {
      buf_push(&b, 0);
    }
  }
  return make_array("[Ljava/lang/reflect/Type;", &b);
}

int64_t jc_member_getGenericExceptionTypes(int64_t member) {
  if (member == 0) jc_throw_null();
  int64_t owner = jc_member_class(member);
  const char *name = jc_member_name_c(member);
  const char *desc = jc_member_desc_c(member);
  int32_t maxIdx = -1;
  for (int32_t i = 0; i < g_root_count; i++) {
    const jc_annotated_root *r = &g_roots[i];
    if (!owner_match(r->owner, owner)) continue;
    if (!str_eq(r->member, name) || !str_eq(r->desc, desc)) continue;
    if (r->context != 0x17) continue;
    if (r->index > maxIdx) maxIdx = r->index;
  }
  anno_buf b = {0};
  for (int32_t idx = 0; idx <= maxIdx; idx++) {
    const jc_annotated_root *r = find_root(owner, name, desc, 0x17, idx);
    if (r != NULL) buf_push(&b, type_from_root(r));
  }
  return make_array("[Ljava/lang/reflect/Type;", &b);
}


/* ------------------------------------------------- annotation toString */

typedef struct anno_strbuf {
  char *p;
  size_t cap;
  size_t n;
} anno_strbuf;

static void asb_put(anno_strbuf *b, const char *s) {
  if (s == NULL) return;
  for (size_t i = 0; s[i] && b->n + 1 < b->cap; i++) b->p[b->n++] = s[i];
  b->p[b->n] = 0;
}

static void asb_ch(anno_strbuf *b, char c) {
  if (b->n + 1 < b->cap) {
    b->p[b->n++] = c;
    b->p[b->n] = 0;
  }
}

static void asb_class_name(anno_strbuf *b, const char *name, int canonical) {
  if (name == NULL) return;
  for (size_t i = 0; name[i]; i++) {
    char c = name[i];
    if (c == '/' || (canonical && c == '$')) c = '.';
    asb_ch(b, c);
  }
}

static void asb_string_value(anno_strbuf *b, int64_t s) {
  asb_ch(b, '"');
  if (s != 0) {
    jc_string *str = (jc_string *)(intptr_t)s;
    for (int32_t i = 0; i < str->length; i++) {
      uint32_t c = str->chars[i];
      if (c == '"' || c == '\\') {
        asb_ch(b, '\\');
        asb_ch(b, (char)c);
      } else if (c == '\n') asb_put(b, "\\n");
      else if (c == '\r') asb_put(b, "\\r");
      else if (c == '\t') asb_put(b, "\\t");
      else if (c < 0x80) asb_ch(b, (char)c);
      else {
        char tmp[8];
        if (c < 0x800) {
          tmp[0] = (char)(0xC0 | (c >> 6));
          tmp[1] = (char)(0x80 | (c & 0x3F));
          tmp[2] = 0;
        } else {
          tmp[0] = (char)(0xE0 | (c >> 12));
          tmp[1] = (char)(0x80 | ((c >> 6) & 0x3F));
          tmp[2] = (char)(0x80 | (c & 0x3F));
          tmp[3] = 0;
        }
        asb_put(b, tmp);
      }
    }
  }
  asb_ch(b, '"');
}

static void anno_format_value(const char *desc, int64_t val, anno_strbuf *b);

static void anno_format_array(const char *desc, int64_t arr, anno_strbuf *b) {
  asb_ch(b, '{');
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    char elem[64];
    const char *ed = desc && desc[0] == '[' ? desc + 1 : "Ljava/lang/Object;";
    snprintf(elem, sizeof elem, "%s", ed);
    for (int32_t i = 0; i < a->length; i++) {
      if (i > 0) asb_put(b, ", ");
      int64_t v;
      if (elem[0] == 'Z' || elem[0] == 'B') v = *(int8_t *)(a->data + (size_t)i * a->elem_size);
      else if (elem[0] == 'C' || elem[0] == 'S') v = *(int16_t *)(a->data + (size_t)i * a->elem_size);
      else if (elem[0] == 'I' || elem[0] == 'F') v = *(int32_t *)(a->data + (size_t)i * a->elem_size);
      else if (elem[0] == 'J' || elem[0] == 'D') v = *(int64_t *)(a->data + (size_t)i * a->elem_size);
      else v = *(int64_t *)(a->data + (size_t)i * a->elem_size);
      if (elem[0] == 'Z') v = v != 0;
      anno_format_value(elem, v, b);
    }
  }
  asb_ch(b, '}');
}

static void anno_append_cstr(anno_strbuf *b, const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) asb_ch(b, s[i]);
}

static void anno_append_jstring(anno_strbuf *b, int64_t s) {
  if (s == 0) return;
  jc_string *str = (jc_string *)(intptr_t)s;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) asb_ch(b, (char)c);
    else {
      char tmp[8];
      size_t n = 0;
      if (c < 0x800) {
        tmp[n++] = (char)(0xC0 | (c >> 6));
        tmp[n++] = (char)(0x80 | (c & 0x3F));
      } else {
        tmp[n++] = (char)(0xE0 | (c >> 12));
        tmp[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (c & 0x3F));
      }
      for (size_t j = 0; j < n; j++) asb_ch(b, tmp[j]);
    }
  }
}

static void anno_format_value(const char *desc, int64_t val, anno_strbuf *b) {
  char tmp[128];
  if (desc == NULL || desc[0] == 0) return;
  if (desc[0] == 'L') {
    if (strcmp(desc, "Ljava/lang/String;") == 0) {
      asb_string_value(b, val);
    } else if (strcmp(desc, "Ljava/lang/Class;") == 0) {
      jc_class *k = (jc_class *)(intptr_t)val;
      if (k != NULL) {
        if (k->name[0] != '[') asb_class_name(b, k->name, 0);
        else asb_put(b, k->name);
        asb_put(b, ".class");
      }
    } else if (val != 0) {
      jc_class *vk = ((jc_object *)(intptr_t)val)->klass;
      if (anno_type_for_impl(vk) != NULL) {
        int64_t ns = jc_anno_toString(val);
        if (ns != 0) anno_append_jstring(b, ns);
      } else {
        int64_t es = jc_obj_toString(val);
        if (es != 0) anno_append_jstring(b, es);
      }
    }
    return;
  }
  switch (desc[0]) {
    case 'Z': asb_put(b, val ? "true" : "false"); break;
    case 'B': snprintf(tmp, sizeof tmp, "%d", (int)(int8_t)val); asb_put(b, tmp); break;
    case 'S': snprintf(tmp, sizeof tmp, "%d", (int)(int16_t)val); asb_put(b, tmp); break;
    case 'I': snprintf(tmp, sizeof tmp, "%d", (int32_t)val); asb_put(b, tmp); break;
    case 'J': snprintf(tmp, sizeof tmp, "%lldL", (long long)val); asb_put(b, tmp); break;
    case 'C':
      asb_ch(b, '\'');
      if (val == '\'' || val == '\\') { asb_ch(b, '\\'); asb_ch(b, (char)val); }
      else if (val >= 32 && val < 127) asb_ch(b, (char)val);
      else snprintf(tmp, sizeof tmp, "\\u%04X", (unsigned)(val & 0xffff)), asb_put(b, tmp);
      asb_ch(b, '\'');
      break;
    case 'F': {
      float f;
      uint32_t u = (uint32_t)val;
      memcpy(&f, &u, 4);
      snprintf(tmp, sizeof tmp, "%gf", (double)f);
      asb_put(b, tmp);
      break;
    }
    case 'D': {
      double d;
      memcpy(&d, &val, 8);
      snprintf(tmp, sizeof tmp, "%g", d);
      asb_put(b, tmp);
      break;
    }
    case 's': asb_string_value(b, val); break;
    case 'c': {
      jc_class *k = (jc_class *)(intptr_t)val;
      if (k != NULL) {
        if (k->name[0] != '[') asb_class_name(b, k->name, 0);
        else asb_put(b, k->name);
        asb_put(b, ".class");
      }
      break;
    }
    case 'e':
      if (val != 0) {
        jc_class *ek = ((jc_object *)(intptr_t)val)->klass;
        (void)ek;
        int64_t s = jc_obj_toString(val);
        if (s != 0) {
          jc_string *str = (jc_string *)(intptr_t)s;
          char ubuf[256];
          size_t un = 0;
          for (int32_t i = 0; i < str->length && un + 1 < sizeof ubuf; i++) {
            uint32_t c = str->chars[i];
            if (c < 0x80) ubuf[un++] = (char)c;
          }
          ubuf[un] = 0;
          asb_put(b, ubuf);
        }
      }
      break;
    case '@': {
      int64_t ns = jc_anno_toString(val);
      if (ns != 0) {
        jc_string *str = (jc_string *)(intptr_t)ns;
        for (int32_t i = 0; i < str->length; i++) {
          uint32_t c = str->chars[i];
          if (c < 0x80) asb_ch(b, (char)c);
        }
      }
      break;
    }
    case '[': anno_format_array(desc, val, b); break;
    default: break;
  }
}

int64_t jc_anno_toString(int64_t obj) {
  if (obj == 0) return jc_string_from_utf8("null", 4);
  jc_object *o = (jc_object *)(intptr_t)obj;
  const jc_anno_type *t = anno_type_for_impl(o->klass);
  if (t == NULL) return jc_obj_toString(obj);
  char buf[4096];
  anno_strbuf b = {buf, sizeof buf, 0};
  buf[0] = 0;
  asb_ch(&b, '@');
  asb_class_name(&b, t->anno ? t->anno->name : o->klass->name, 1);
  asb_ch(&b, '(');
  int omit_value = t->elem_count == 1 && t->elems != NULL &&
                   strcmp(t->elems[0].name, "value") == 0;
  for (int32_t i = 0; i < t->elem_count; i++) {
    if (i > 0) asb_put(&b, ", ");
    const jc_anno_elem *el = &t->elems[i];
    if (!omit_value) {
      asb_put(&b, el->name);
      asb_ch(&b, '=');
    }
    int64_t val = *(int64_t *)((char *)o + el->offset);
    anno_format_value(el->desc, val, &b);
  }
  asb_ch(&b, ')');
  return jc_string_from_utf8(buf, (int32_t)b.n);
}

/* Built-in java.lang.annotation enum constants (RetentionPolicy, ElementType). */
int64_t jc_anno_enum_of(int32_t which, int32_t ordinal) {
  static int64_t cache[2][32];
  static const char *ret_names[] = {"SOURCE", "CLASS", "RUNTIME"};
  static const char *et_names[] = {"TYPE", "FIELD", "METHOD", "PARAMETER", "CONSTRUCTOR",
    "LOCAL_VARIABLE", "ANNOTATION_TYPE", "PACKAGE", "TYPE_PARAMETER", "TYPE_USE",
    "MODULE", "RECORD_COMPONENT"};
  if (which < 0 || which > 1 || ordinal < 0 || ordinal >= 32) return 0;
  if (cache[which][ordinal] != 0) return cache[which][ordinal];
  const char *cls_name = which == 0 ? "java/lang/annotation/RetentionPolicy"
                                    : "java/lang/annotation/ElementType";
  jc_class *k = jc_class_for_name(cls_name);
  if (k == NULL) return 0;
  const char *name = NULL;
  if (which == 0 && ordinal < 3) name = ret_names[ordinal];
  if (which == 1 && ordinal < 12) name = et_names[ordinal];
  if (name == NULL) return 0;
  jc_enum *e = (jc_enum *)jc_alloc(k);
  e->name = (jc_string *)(intptr_t)jc_string_from_utf8(name, (int32_t)strlen(name));
  e->ordinal = ordinal;
  cache[which][ordinal] = (int64_t)(intptr_t)e;
  return cache[which][ordinal];
}


/* --------------------------------------- generic AnnotatedElement dispatch */

int64_t jc_element_getAnnotation(int64_t element, int64_t anno) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getAnnotation(element, anno);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_annotation(element, anno);
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_annotation(element, anno);
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_getAnnotation(element, anno);
  return jc_member_getAnnotation(element, anno);
}

int64_t jc_element_getDeclaredAnnotation(int64_t element, int64_t anno) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getDeclaredAnnotation(element, anno);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_annotation(element, anno);
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_annotation(element, anno);
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_getDeclaredAnnotation(element, anno);
  return jc_member_getDeclaredAnnotation(element, anno);
}

int32_t jc_element_isAnnotationPresent(int64_t element, int64_t anno) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_isAnnotationPresent(element, anno);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_annotation(element, anno) != 0;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_annotation(element, anno) != 0;
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_isAnnotationPresent(element, anno);
  return jc_member_isAnnotationPresent(element, anno);
}

int64_t jc_element_getAnnotations(int64_t element) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getAnnotations(element);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_annotation_list(element);
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_annotation_list(element);
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_getAnnotations(element);
  return jc_member_getAnnotations(element);
}

int64_t jc_element_getAnnotationsByType(int64_t element, int64_t anno) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getAnnotationsByType(element, anno);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_by_type(element, anno);
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_by_type(element, anno);
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_getAnnotationsByType(element, anno);
  return jc_member_getAnnotationsByType(element, anno);
}

int64_t jc_element_getDeclaredAnnotationsByType(int64_t element, int64_t anno) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getDeclaredAnnotationsByType(element, anno);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_by_type(element, anno);
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_by_type(element, anno);
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_getDeclaredAnnotationsByType(element, anno);
  return jc_member_getDeclaredAnnotationsByType(element, anno);
}

int64_t jc_element_getDeclaredAnnotations(int64_t element) {
  if (element == 0) jc_throw_null();
  if (jc_is_class_object(element)) return jc_class_getDeclaredAnnotations(element);
  jc_class *k = ((jc_object *)(intptr_t)element)->klass;
  if (k != NULL && strcmp(k->name, "java/lang/reflect/Parameter") == 0)
    return parameter_annotation_list(element);
  if (k != NULL && strcmp(k->name, "java/lang/reflect/RecordComponent") == 0)
    return component_annotation_list(element);
  if (k != NULL && strncmp(k->name, "jc/Annotated", 12) == 0)
    return jc_annotated_type_getAnnotations(element);
  return jc_member_getAnnotations(element);
}


/* ------------------------------------------------------- annotation equals */

static int anno_value_equal(const char *desc, int64_t a, int64_t b) {
  if (desc == NULL || desc[0] == 0) return a == b;
  if (desc[0] == '[') {
    if (a == b) return 1;
    if (a == 0 || b == 0) return 0;
    jc_array *aa = (jc_array *)(intptr_t)a;
    jc_array *ab = (jc_array *)(intptr_t)b;
    if (aa->length != ab->length) return 0;
    char elem[64];
    snprintf(elem, sizeof elem, "%s", desc + 1);
    for (int32_t i = 0; i < aa->length; i++) {
      int64_t va, vb;
      if (elem[0] == 'Z' || elem[0] == 'B') {
        va = *(int8_t *)(aa->data + (size_t)i * aa->elem_size);
        vb = *(int8_t *)(ab->data + (size_t)i * ab->elem_size);
      } else if (elem[0] == 'C' || elem[0] == 'S') {
        va = *(int16_t *)(aa->data + (size_t)i * aa->elem_size);
        vb = *(int16_t *)(ab->data + (size_t)i * ab->elem_size);
      } else if (elem[0] == 'I' || elem[0] == 'F') {
        va = *(int32_t *)(aa->data + (size_t)i * aa->elem_size);
        vb = *(int32_t *)(ab->data + (size_t)i * ab->elem_size);
      } else if (elem[0] == 'J' || elem[0] == 'D') {
        va = *(int64_t *)(aa->data + (size_t)i * aa->elem_size);
        vb = *(int64_t *)(ab->data + (size_t)i * ab->elem_size);
      } else {
        va = *(int64_t *)(aa->data + (size_t)i * aa->elem_size);
        vb = *(int64_t *)(ab->data + (size_t)i * ab->elem_size);
      }
      if (elem[0] == 'Z') { va = va != 0; vb = vb != 0; }
      if (!anno_value_equal(elem, va, vb)) return 0;
    }
    return 1;
  }
  if (desc[0] == 'L') {
    if (strcmp(desc, "Ljava/lang/String;") == 0)
      return a == b || (a != 0 && b != 0 && jc_str_equals(a, b));
    if (strcmp(desc, "Ljava/lang/Class;") == 0) return a == b;
    if (a == b) return 1;
    if (a == 0 || b == 0) return 0;
    jc_class *ka = ((jc_object *)(intptr_t)a)->klass;
    jc_class *kb = ((jc_object *)(intptr_t)b)->klass;
    if (ka != NULL && strncmp(ka->name, "jc/Anno$", 8) == 0) return jc_anno_equals(a, b);
    return a == b;
  }
  if (desc[0] == 'F') return (uint32_t)a == (uint32_t)b;
  if (desc[0] == 'D') return a == b;
  return a == b;
}

int64_t jc_anno_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_object *oa = (jc_object *)(intptr_t)a;
  jc_object *ob = (jc_object *)(intptr_t)b;
  const jc_anno_type *ta = anno_type_for_impl(oa->klass);
  const jc_anno_type *tb = anno_type_for_impl(ob->klass);
  if (ta == NULL || tb == NULL || ta->anno != tb->anno) return 0;
  for (int32_t i = 0; i < ta->elem_count; i++) {
    const jc_anno_elem *el = &ta->elems[i];
    int64_t va = *(int64_t *)((char *)oa + el->offset);
    int64_t vb = *(int64_t *)((char *)ob + el->offset);
    if (!anno_value_equal(el->desc, va, vb)) return 0;
  }
  return 1;
}
