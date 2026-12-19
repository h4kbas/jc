#ifndef JC_DEBUG_H
#define JC_DEBUG_H
#include "jc.h"

typedef struct JvmtiMethod {
  jc_class *cls;
  const char *name;
  const char *desc;
  int32_t access;
  int32_t is_dynamic;
  const uint8_t *code;
  int32_t code_len;
  int32_t max_locals;
  int32_t arg_slots;
  const uint8_t *orig;
  int32_t orig_len;
  const int32_t *line_bci;
  const int32_t *line_num;
  int32_t line_count;
  const int32_t *local_start;
  const int32_t *local_len;
  const int32_t *local_slot;
  const char **local_name;
  const char **local_desc;
  int32_t local_count;
  int32_t obsolete;
  struct JvmtiMethod *next;
} JvmtiMethod;

typedef struct JvmtiField {
  jc_class *cls;
  const char *name;
  const char *desc;
  int32_t access;
  int32_t is_static;
  int32_t offset;
  int64_t addr;
  struct JvmtiField *next;
} JvmtiField;

JvmtiMethod *jc_debug_method_get(jc_class *cls, const char *name, const char *desc);
JvmtiField *jc_debug_field_get(jc_class *cls, const char *name, const char *desc);
void jc_debug_loaded_classes(jc_class ***out, int32_t *count);
void jc_jvmti_mark_active(void);
const char *jc_debug_source_file(jc_class *k);

#endif
