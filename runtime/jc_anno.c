/* Runtime annotations collected at compile time. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_annotation_entry {
  jc_class *owner;
  const char *member; /* NULL for class-level annotations */
  int32_t kind;       /* 0 class, 1 method, 2 field */
  jc_class *anno;
  int64_t (*factory)(void);
} jc_annotation_entry;

static const jc_annotation_entry *g_annos;
static int32_t g_count;

void jc_register_annotations(const jc_annotation_entry *entries, int32_t count) {
  g_annos = entries;
  g_count = count;
}

static int matches(const jc_annotation_entry *e, int32_t kind, int64_t owner, const char *member,
                   int64_t anno) {
  if (e->kind != kind) return 0;
  if ((int64_t)(intptr_t)e->owner != owner) return 0;
  if (anno != 0 && (int64_t)(intptr_t)e->anno != anno) return 0;
  if (member != NULL) {
    if (e->member == NULL || strcmp(e->member, member) != 0) return 0;
  } else if (e->member != NULL) {
    return 0;
  }
  return 1;
}

int64_t jc_annotation_lookup(int32_t kind, int64_t owner, const char *member, int64_t anno) {
  for (int32_t i = 0; i < g_count; i++) {
    if (matches(&g_annos[i], kind, owner, member, anno)) {
      return g_annos[i].factory();
    }
  }
  return 0;
}

int64_t jc_annotation_list(int32_t kind, int64_t owner, const char *member) {
  int32_t n = 0;
  for (int32_t i = 0; i < g_count; i++) {
    if (matches(&g_annos[i], kind, owner, member, 0)) n++;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/annotation/Annotation;"), n, 8);
  int64_t *slots = (int64_t *)a->data;
  int32_t k = 0;
  for (int32_t i = 0; i < g_count; i++) {
    if (matches(&g_annos[i], kind, owner, member, 0)) slots[k++] = g_annos[i].factory();
  }
  return (int64_t)(intptr_t)a;
}

/* Class-level entry points. */
int64_t jc_class_getAnnotation(int64_t cls, int64_t anno) {
  if (cls == 0 || anno == 0) return 0;
  return jc_annotation_lookup(0, cls, NULL, anno);
}

int32_t jc_class_isAnnotationPresent(int64_t cls, int64_t anno) {
  return jc_class_getAnnotation(cls, anno) != 0;
}

int64_t jc_class_getAnnotations(int64_t cls) {
  if (cls == 0) return 0;
  return jc_annotation_list(0, cls, NULL);
}

/* Member-level entry points (Method/Constructor/Field). */
int64_t jc_member_getAnnotation(int64_t member, int64_t anno) {
  if (member == 0 || anno == 0) return 0;
  int32_t kind = jc_member_kind(member);
  if (kind == 1) kind = 1; /* constructors share the method table */
  return jc_annotation_lookup(kind, jc_member_class(member), jc_member_name_c(member), anno);
}

int32_t jc_member_isAnnotationPresent(int64_t member, int64_t anno) {
  return jc_member_getAnnotation(member, anno) != 0;
}

int64_t jc_member_getAnnotations(int64_t member) {
  if (member == 0) return 0;
  return jc_annotation_list(jc_member_kind(member), jc_member_class(member), jc_member_name_c(member));
}
