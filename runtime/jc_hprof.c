/* HPROF 1.0.2 heap dump writer.
 *
 * Emits class metadata and a reachable-object graph using the collector's
 * object enumerator. IDs are stable object addresses (8-byte id size), which
 * matches the non-moving Boehm collector used by the runtime. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(JC_NO_GC)
#if defined(__has_include)
#if __has_include(<gc/gc_mark.h>)
#include <gc/gc_mark.h>
#define JC_HPROF_HAVE_GC_MARK 1
#elif __has_include(<gc_mark.h>)
#include <gc_mark.h>
#define JC_HPROF_HAVE_GC_MARK 1
#endif
#endif
#endif
#if !defined(JC_NO_GC) && defined(JC_HPROF_HAVE_GC_MARK)
#define JC_HPROF_ENUM_OBJECTS 1
#endif

#define HP_ID_SIZE 8u
#define HP_SEGMENT_LIMIT (1024u * 1024u)

typedef struct HPStr {
  char *text;
  uint64_t id;
  struct HPStr *next;
} HPStr;

#define HP_STR_BUCKETS 1024

typedef struct HPOut {
  FILE *f;
  int err;
  int64_t bytes;
  uint64_t next_str_id;
  HPStr *str_buckets[HP_STR_BUCKETS];
  uint8_t *segment;
  size_t seg_len;
  size_t seg_cap;
} HPOut;

static uint32_t hp_be32(uint32_t v, uint8_t *p) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
  return 4;
}
static void hp_put_u16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)v;
}
static void hp_put_u32(uint8_t *p, uint32_t v) { hp_be32(v, p); }
static void hp_put_u64(uint8_t *p, uint64_t v) {
  p[0] = (uint8_t)(v >> 56);
  p[1] = (uint8_t)(v >> 48);
  p[2] = (uint8_t)(v >> 40);
  p[3] = (uint8_t)(v >> 32);
  p[4] = (uint8_t)(v >> 24);
  p[5] = (uint8_t)(v >> 16);
  p[6] = (uint8_t)(v >> 8);
  p[7] = (uint8_t)v;
}

static int hp_file_bytes(HPOut *h, const void *data, size_t n) {
  if (h->err || n == 0) return !h->err;
  if (fwrite(data, 1, n, h->f) != n) {
    h->err = 1;
    return 0;
  }
  h->bytes += (int64_t)n;
  return 1;
}
static int hp_file_begin(HPOut *h, uint8_t tag, uint32_t len) {
  uint8_t hdr[9];
  hdr[0] = tag;
  hp_put_u32(hdr + 1, 0);
  hp_put_u32(hdr + 5, len);
  return hp_file_bytes(h, hdr, sizeof hdr);
}
static void hp_file_record(HPOut *h, uint8_t tag, const void *body, uint32_t len) {
  if (!hp_file_begin(h, tag, len)) return;
  hp_file_bytes(h, body, len);
}

static void hp_file_u64(HPOut *h, uint64_t v) {
  uint8_t b[8];
  hp_put_u64(b, v);
  hp_file_bytes(h, b, 8);
}
static void hp_file_u32(HPOut *h, uint32_t v) {
  uint8_t b[4];
  hp_put_u32(b, v);
  hp_file_bytes(h, b, 4);
}

static void hp_seg_need(HPOut *h, size_t extra) {
  if (h->err) return;
  if (h->seg_len + extra <= h->seg_cap) return;
  size_t cap = h->seg_cap ? h->seg_cap * 2 : 4096;
  while (cap < h->seg_len + extra) cap *= 2;
  uint8_t *np = (uint8_t *)realloc(h->segment, cap);
  if (np == NULL) {
    h->err = 1;
    return;
  }
  h->segment = np;
  h->seg_cap = cap;
}
static void hp_seg_bytes(HPOut *h, const void *data, size_t n) {
  if (h->err || n == 0) return;
  hp_seg_need(h, n);
  if (h->err) return;
  memcpy(h->segment + h->seg_len, data, n);
  h->seg_len += n;
}
static void hp_seg_u1(HPOut *h, uint8_t v) { hp_seg_bytes(h, &v, 1); }
static void hp_seg_u2(HPOut *h, uint16_t v) {
  uint8_t b[2];
  hp_put_u16(b, v);
  hp_seg_bytes(h, b, 2);
}
static void hp_seg_u4(HPOut *h, uint32_t v) {
  uint8_t b[4];
  hp_put_u32(b, v);
  hp_seg_bytes(h, b, 4);
}
static void hp_seg_u8(HPOut *h, uint64_t v) {
  uint8_t b[8];
  hp_put_u64(b, v);
  hp_seg_bytes(h, b, 8);
}
static void hp_seg_flush(HPOut *h) {
  if (h->err || h->seg_len == 0) {
    h->seg_len = 0;
    return;
  }
  if (h->seg_len > 0xffffffffu) {
    h->err = 1;
    h->seg_len = 0;
    return;
  }
  if (!hp_file_begin(h, 0x1c, (uint32_t)h->seg_len)) return;
  hp_file_bytes(h, h->segment, h->seg_len);
  h->seg_len = 0;
}

static uint64_t hp_hash_str(const char *s) {
  uint64_t h = 1469598103934665603ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= (uint64_t)*p;
    h *= 1099511628211ULL;
  }
  return h;
}

static uint64_t hp_string(HPOut *h, const char *s) {
  if (s == NULL) s = "";
  size_t bucket = (size_t)(hp_hash_str(s) & (HP_STR_BUCKETS - 1));
  for (HPStr *e = h->str_buckets[bucket]; e != NULL; e = e->next) {
    if (strcmp(e->text, s) == 0) return e->id;
  }
  size_t n = strlen(s);
  HPStr *e = (HPStr *)malloc(sizeof *e);
  char *copy = (char *)malloc(n + 1);
  if (e == NULL || copy == NULL) {
    free(e);
    free(copy);
    h->err = 1;
    return 0;
  }
  memcpy(copy, s, n + 1);
  e->text = copy;
  e->id = h->next_str_id++;
  e->next = h->str_buckets[bucket];
  h->str_buckets[bucket] = e;
  if (n > 0xffffffffu - HP_ID_SIZE) {
    h->err = 1;
    return e->id;
  }
  hp_file_begin(h, 0x01, (uint32_t)(HP_ID_SIZE + n));
  hp_file_u64(h, e->id);
  hp_file_bytes(h, s, n);
  return e->id;
}

static void hp_strings_free(HPOut *h) {
  for (int i = 0; i < HP_STR_BUCKETS; i++) {
    HPStr *e = h->str_buckets[i];
    while (e != NULL) {
      HPStr *next = e->next;
      free(e->text);
      free(e);
      e = next;
    }
  }
}

static int hp_type_for_desc(const char *desc) {
  if (desc == NULL || desc[0] == 0) return 0;
  switch (desc[0]) {
    case 'L': case '[': return 2;
    case 'Z': return 4;
    case 'C': return 5;
    case 'F': return 6;
    case 'D': return 7;
    case 'B': return 8;
    case 'S': return 9;
    case 'I': return 10;
    case 'J': return 11;
    default: return 0;
  }
}
static int hp_type_size(int type) {
  switch (type) {
    case 2: return (int)HP_ID_SIZE;
    case 4: case 8: return 1;
    case 5: case 9: return 2;
    case 6: case 10: return 4;
    case 7: case 11: return 8;
    default: return 0;
  }
}

typedef struct HPField {
  const char *name;
  uint64_t name_id;
  int type;
  int off;
  int size;
} HPField;

typedef struct HPClassInfo {
  jc_class *k;
  uint32_t serial;
  int prepared;
  uint64_t name_id;
  HPField *fields;
  int nfields;
  uint32_t total_size;
} HPClassInfo;

typedef struct HPClasses {
  HPClassInfo *items;
  int n;
  int cap;
  uint32_t *slots;
  int slot_cap;
} HPClasses;

static size_t hp_ptr_hash(void *p) {
  uintptr_t v = (uintptr_t)p;
  v ^= v >> 33;
  v *= 0xff51afd7ed558ccdULL;
  v ^= v >> 33;
  return (size_t)v;
}
static void hp_cls_rehash(HPClasses *cs, int cap) {
  uint32_t *slots = (uint32_t *)calloc((size_t)cap, sizeof(uint32_t));
  if (slots == NULL) return;
  free(cs->slots);
  cs->slots = slots;
  cs->slot_cap = cap;
  for (int i = 0; i < cs->n; i++) {
    size_t h = hp_ptr_hash(cs->items[i].k) & (size_t)(cap - 1);
    while (slots[h] != 0) h = (h + 1) & (size_t)(cap - 1);
    slots[h] = (uint32_t)(i + 1);
  }
}
static int hp_cls_find(HPClasses *cs, jc_class *k) {
  if (k == NULL || cs->slot_cap == 0) return -1;
  size_t mask = (size_t)(cs->slot_cap - 1);
  size_t h = hp_ptr_hash(k) & mask;
  for (size_t probe = 0; probe < (size_t)cs->slot_cap; probe++) {
    uint32_t s = cs->slots[h];
    if (s == 0) return -1;
    if (cs->items[s - 1].k == k) return (int)(s - 1);
    h = (h + 1) & mask;
  }
  return -1;
}
static int hp_cls_add(HPClasses *cs, jc_class *k) {
  if (k == NULL) return -1;
  int found = hp_cls_find(cs, k);
  if (found >= 0) return found;
  if (cs->n >= cs->cap) {
    int cap = cs->cap ? cs->cap * 2 : 64;
    HPClassInfo *items = (HPClassInfo *)realloc(cs->items, (size_t)cap * sizeof *items);
    if (items == NULL) return -1;
    cs->items = items;
    cs->cap = cap;
  }
  if (cs->slot_cap == 0) hp_cls_rehash(cs, 128);
  else if ((cs->n + 1) * 2 >= cs->slot_cap) hp_cls_rehash(cs, cs->slot_cap * 2);
  if (cs->slots == NULL) return -1;
  int idx = cs->n++;
  memset(&cs->items[idx], 0, sizeof cs->items[idx]);
  cs->items[idx].k = k;
  cs->items[idx].serial = (uint32_t)(idx + 1);
  size_t mask = (size_t)(cs->slot_cap - 1);
  size_t h = hp_ptr_hash(k) & mask;
  while (cs->slots[h] != 0) h = (h + 1) & mask;
  cs->slots[h] = (uint32_t)(idx + 1);
  return idx;
}
static void hp_cls_add_chain(HPClasses *cs, jc_class *k) {
  while (k != NULL) {
    if (hp_cls_find(cs, k) >= 0) break;
    hp_cls_add(cs, k);
    k = k->super;
  }
}

static uint32_t hp_cls_prepare(HPOut *h, HPClasses *cs, int idx) {
  if (idx < 0 || idx >= cs->n) return 0;
  HPClassInfo *ci = &cs->items[idx];
  if (ci->prepared) return ci->total_size;
  jc_class *k = ci->k;
  if (k != NULL && k->super != NULL && hp_cls_find(cs, k->super) < 0) {
    hp_cls_add_chain(cs, k->super);
    ci = &cs->items[idx];
  }
  ci->prepared = 1;
  const char *kname = (k != NULL && k->name != NULL) ? k->name : "";
  ci->name_id = hp_string(h, kname);
  uint32_t super_size = 0;
  if (k != NULL && k->super != NULL) {
    int sidx = hp_cls_find(cs, k->super);
    if (sidx >= 0) super_size = hp_cls_prepare(h, cs, sidx);
  }
  ci = &cs->items[idx];
  if (strcmp(kname, "java/lang/String") == 0) {
    ci->fields = (HPField *)calloc(2, sizeof(HPField));
    if (ci->fields != NULL) {
      ci->fields[0].name = "value";
      ci->fields[0].type = 2;
      ci->fields[0].size = (int)HP_ID_SIZE;
      ci->fields[0].name_id = hp_string(h, "value");
      ci->fields[1].name = "hash";
      ci->fields[1].type = 10;
      ci->fields[1].size = 4;
      ci->fields[1].name_id = hp_string(h, "hash");
      ci->nfields = 2;
      ci->total_size = super_size + (uint32_t)HP_ID_SIZE + 4u;
    }
    return ci->total_size;
  }
  const jc_jni_field *jf = NULL;
  int32_t jc = 0;
  jf = jc_jni_fields_for(k, &jc);
  int count = 0;
  for (int32_t i = 0; i < jc; i++) {
    if (jf[i].flags & 1) continue;
    if (hp_type_for_desc(jf[i].desc) == 0) continue;
    count++;
  }
  if (count > 0) {
    ci->fields = (HPField *)calloc((size_t)count, sizeof(HPField));
    if (ci->fields != NULL) {
      int out = 0;
      uint32_t total = super_size;
      for (int32_t i = 0; i < jc && out < count; i++) {
        if (jf[i].flags & 1) continue;
        int type = hp_type_for_desc(jf[i].desc);
        if (type == 0) continue;
        HPField *f = &ci->fields[out++];
        f->name = jf[i].name;
        f->name_id = hp_string(h, jf[i].name != NULL ? jf[i].name : "");
        f->type = type;
        f->off = jf[i].offset;
        f->size = hp_type_size(type);
        total += (uint32_t)f->size;
      }
      ci->nfields = out;
      ci->total_size = total;
    }
  } else {
    ci->total_size = super_size;
  }
  return ci->total_size;
}

typedef struct HPObjEntry {
  void *ptr;
  size_t bytes;
} HPObjEntry;

typedef struct HPObjects {
  HPObjEntry *items;
  size_t n;
  size_t cap;
} HPObjects;

static void hp_objects_append(HPObjects *objs, void *ptr, size_t bytes) {
  if (objs->n >= objs->cap) {
    size_t cap = objs->cap ? objs->cap * 2 : 1024;
    HPObjEntry *items = (HPObjEntry *)realloc(objs->items, cap * sizeof *items);
    if (items == NULL) return;
    objs->items = items;
    objs->cap = cap;
  }
  objs->items[objs->n].ptr = ptr;
  objs->items[objs->n].bytes = bytes;
  objs->n++;
}

#ifdef JC_HPROF_ENUM_OBJECTS
static void hp_walk_cb(void *obj, size_t bytes, void *data) {
  if (obj == NULL) return;
  hp_objects_append((HPObjects *)data, obj, bytes);
}
static void *hp_walk_locked(void *arg) {
  GC_enumerate_reachable_objects_inner(hp_walk_cb, arg);
  return NULL;
}
#endif

static void hp_emit_class_dump(HPOut *h, HPClassInfo *ci) {
  jc_class *k = ci->k;
  hp_seg_u1(h, 0x20);
  hp_seg_u8(h, (uint64_t)(uintptr_t)k);
  hp_seg_u4(h, 0);
  hp_seg_u8(h, k != NULL && k->super != NULL
                   ? (uint64_t)(uintptr_t)k->super : 0);
  hp_seg_u8(h, 0);
  hp_seg_u8(h, 0);
  hp_seg_u8(h, 0);
  hp_seg_u8(h, 0);
  hp_seg_u8(h, 0);
  hp_seg_u4(h, ci->total_size);
  hp_seg_u2(h, 0);
  hp_seg_u2(h, 0);
  hp_seg_u2(h, (uint16_t)ci->nfields);
  for (int i = 0; i < ci->nfields; i++) {
    hp_seg_u8(h, ci->fields[i].name_id);
    hp_seg_u1(h, (uint8_t)ci->fields[i].type);
  }
}

static int hp_array_prim_type(char c) {
  switch (c) {
    case 'Z': return 4;
    case 'C': return 5;
    case 'F': return 6;
    case 'D': return 7;
    case 'B': return 8;
    case 'S': return 9;
    case 'I': return 10;
    case 'J': return 11;
    default: return 0;
  }
}

static void hp_emit_prim_slot(HPOut *h, const char *data, int size) {
  if (size == 1) {
    hp_seg_u1(h, (uint8_t)data[0]);
  } else if (size == 2) {
    uint16_t v = 0;
    memcpy(&v, data, 2);
    hp_seg_u2(h, v);
  } else if (size == 4) {
    uint32_t v = 0;
    memcpy(&v, data, 4);
    hp_seg_u4(h, v);
  } else if (size == 8) {
    uint64_t v = 0;
    memcpy(&v, data, 8);
    hp_seg_u8(h, v);
  }
}

static void hp_emit_array(HPOut *h, void *ptr, jc_class *k) {
  jc_array *a = (jc_array *)ptr;
  const char *name = k->name != NULL ? k->name : "";
  if (a->length < 0) return;
  int32_t len = a->length;
  uint64_t id = (uint64_t)(uintptr_t)ptr;
  if (name[0] == '[' && (name[1] == 'L' || name[1] == '[')) {
    hp_seg_u1(h, 0x22);
    hp_seg_u8(h, id);
    hp_seg_u4(h, 0);
    hp_seg_u4(h, (uint32_t)len);
    hp_seg_u8(h, (uint64_t)(uintptr_t)k);
    int stride = a->elem_size > 0 ? a->elem_size : (int)sizeof(int64_t);
    for (int32_t i = 0; i < len; i++) {
      uint64_t elem = 0;
      if (stride >= (int)sizeof(int64_t)) {
        int64_t v = 0;
        memcpy(&v, a->data + (size_t)i * (size_t)stride, sizeof v);
        elem = (uint64_t)v;
      } else if (stride == 4) {
        int32_t v = 0;
        memcpy(&v, a->data + (size_t)i * (size_t)stride, sizeof v);
        elem = (uint64_t)(int64_t)v;
      }
      hp_seg_u8(h, elem);
    }
    return;
  }
  int type = name[0] == '[' ? hp_array_prim_type(name[1]) : 0;
  if (type == 0) return;
  int size = a->elem_size > 0 ? a->elem_size : hp_type_size(type);
  hp_seg_u1(h, 0x23);
  hp_seg_u8(h, id);
  hp_seg_u4(h, 0);
  hp_seg_u4(h, (uint32_t)len);
  hp_seg_u1(h, (uint8_t)type);
  for (int32_t i = 0; i < len; i++) {
    hp_emit_prim_slot(h, a->data + (size_t)i * (size_t)size, size);
  }
}

static void hp_emit_instance_fields(HPOut *h, HPClasses *cs, void *ptr,
                                    int idx) {
  if (idx < 0 || idx >= cs->n) return;
  HPClassInfo *ci = &cs->items[idx];
  jc_class *k = ci->k;
  if (k == NULL) return;
  char *base = (char *)ptr;
  for (int i = 0; i < ci->nfields; i++) {
    HPField *f = &ci->fields[i];
    int64_t raw = 0;
    if (f->off >= 0 && k->size >= 0 &&
        (size_t)f->off + sizeof raw <= (size_t)k->size) {
      memcpy(&raw, base + f->off, sizeof raw);
    }
    if (f->type == 2) {
      hp_seg_u8(h, (uint64_t)raw);
    } else {
      int size = f->size;
      uint8_t tmp[8];
      memset(tmp, 0, sizeof tmp);
      memcpy(tmp, &raw, (size_t)(size <= 8 ? size : 8));
      if (size == 1) hp_seg_u1(h, tmp[0]);
      else if (size == 2) { uint16_t v; memcpy(&v, tmp, 2); hp_seg_u2(h, v); }
      else if (size == 4) { uint32_t v; memcpy(&v, tmp, 4); hp_seg_u4(h, v); }
      else if (size == 8) { uint64_t v; memcpy(&v, tmp, 8); hp_seg_u8(h, v); }
    }
  }
  if (k->super != NULL) {
    int sidx = hp_cls_find(cs, k->super);
    if (sidx >= 0) hp_emit_instance_fields(h, cs, ptr, sidx);
  }
}

static void hp_emit_string(HPOut *h, HPClasses *cs, int cidx, void *ptr) {
  jc_string *s = (jc_string *)ptr;
  uint64_t id = (uint64_t)(uintptr_t)ptr;
  uint64_t chars_id = (uint64_t)(uintptr_t)s->chars;
  HPClassInfo *ci = &cs->items[cidx];
  if (s->chars != NULL) {
    hp_seg_u1(h, 0x23);
    hp_seg_u8(h, chars_id);
    hp_seg_u4(h, 0);
    hp_seg_u4(h, (uint32_t)(s->length > 0 ? s->length : 0));
    hp_seg_u1(h, 5);
    for (int32_t i = 0; i < s->length; i++) hp_seg_u2(h, s->chars[i]);
  }
  hp_seg_u1(h, 0x21);
  hp_seg_u8(h, id);
  hp_seg_u4(h, 0);
  hp_seg_u8(h, (uint64_t)(uintptr_t)ci->k);
  hp_seg_u4(h, ci->total_size);
  hp_seg_u8(h, chars_id);
  hp_seg_u4(h, (uint32_t)s->hash);
}

static void hp_emit_object(HPOut *h, HPClasses *cs, void *ptr) {
  if (ptr == NULL) return;
  jc_object *o = (jc_object *)ptr;
  jc_class *k = o->klass;
  if (k == NULL || !jc_is_class_ptr((int64_t)(uintptr_t)k)) return;
  int cidx = hp_cls_find(cs, k);
  if (cidx < 0) return;
  if (h->seg_len > HP_SEGMENT_LIMIT) hp_seg_flush(h);
  const char *kname = k->name != NULL ? k->name : "";
  if (k->kind == JC_KIND_ARRAY) {
    hp_emit_array(h, ptr, k);
    return;
  }
  if (strcmp(kname, "java/lang/String") == 0) {
    hp_emit_string(h, cs, cidx, ptr);
    return;
  }
  HPClassInfo *ci = &cs->items[cidx];
  hp_seg_u1(h, 0x21);
  hp_seg_u8(h, (uint64_t)(uintptr_t)ptr);
  hp_seg_u4(h, 0);
  hp_seg_u8(h, (uint64_t)(uintptr_t)k);
  hp_seg_u4(h, ci->total_size);
  if (ci->total_size > 0) hp_emit_instance_fields(h, cs, ptr, cidx);
}

int32_t jc_diag_heap_dump(const char *path, int32_t live, int64_t *bytes_out,
                          char *err, size_t errcap) {
  if (err != NULL && errcap > 0) err[0] = 0;
  if (bytes_out != NULL) *bytes_out = 0;
  if (path == NULL || path[0] == 0) {
    if (err != NULL && errcap > 0) snprintf(err, errcap, "Heap dump file name is empty");
    return 0;
  }
  FILE *probe = fopen(path, "rb");
  if (probe != NULL) {
    fclose(probe);
    if (err != NULL && errcap > 0)
      snprintf(err, errcap, "File exists: %s", path);
    return 0;
  }
  if (live) jc_system_gc();
#ifndef JC_NO_GC
  GC_gcollect();
#endif
  HPObjects objs;
  memset(&objs, 0, sizeof objs);
#ifdef JC_HPROF_ENUM_OBJECTS
  GC_call_with_alloc_lock(hp_walk_locked, &objs);
#endif
  HPClasses cs;
  memset(&cs, 0, sizeof cs);
  int32_t compiled_n = 0;
  jc_class **compiled = jc_runtime_class_list(&compiled_n);
  for (int32_t i = 0; i < compiled_n; i++) hp_cls_add_chain(&cs, compiled[i]);
  int32_t runtime_n = jc_classloader_collect_runtime_classes(NULL, 0);
  if (runtime_n > 0) {
    jc_class **runtime = (jc_class **)calloc((size_t)runtime_n + 8, sizeof(jc_class *));
    if (runtime != NULL) {
      int32_t got = jc_classloader_collect_runtime_classes(runtime, runtime_n + 8);
      for (int32_t i = 0; i < got; i++) hp_cls_add_chain(&cs, runtime[i]);
      free(runtime);
    }
  }
  for (size_t i = 0; i < objs.n; i++) {
    jc_object *o = (jc_object *)objs.items[i].ptr;
    jc_class *k = o != NULL ? o->klass : NULL;
    if (k != NULL && jc_is_class_ptr((int64_t)(uintptr_t)k))
      hp_cls_add_chain(&cs, k);
  }

  HPOut h;
  memset(&h, 0, sizeof h);
  h.f = fopen(path, "wb");
  if (h.f == NULL) {
    if (err != NULL && errcap > 0) snprintf(err, errcap, "Unable to create heap dump file");
    free(objs.items);
    free(cs.items);
    free(cs.slots);
    return 0;
  }
  h.next_str_id = 1;
  const char magic[] = "JAVA PROFILE 1.0.2";
  hp_file_bytes(&h, magic, sizeof magic);
  uint8_t idsz[4];
  hp_put_u32(idsz, HP_ID_SIZE);
  hp_file_bytes(&h, idsz, 4);
  hp_file_u64(&h, (uint64_t)jc_system_currentTimeMillis());

  for (int i = 0; i < cs.n; i++) hp_cls_prepare(&h, &cs, i);
  for (int i = 0; i < cs.n; i++) {
    HPClassInfo *ci = &cs.items[i];
    hp_file_begin(&h, 0x02, (uint32_t)(4 + HP_ID_SIZE + 4 + HP_ID_SIZE));
    hp_file_u32(&h, ci->serial);
    hp_file_u64(&h, (uint64_t)(uintptr_t)ci->k);
    hp_file_u32(&h, 0);
    hp_file_u64(&h, ci->name_id);
  }

  for (int i = 0; i < cs.n; i++) hp_emit_class_dump(&h, &cs.items[i]);
  for (int i = 0; i < cs.n; i++) {
    hp_seg_u1(&h, 0x05);
    hp_seg_u8(&h, (uint64_t)(uintptr_t)cs.items[i].k);
  }
  for (size_t i = 0; i < objs.n; i++) hp_emit_object(&h, &cs, objs.items[i].ptr);
  hp_seg_flush(&h);
  hp_file_record(&h, 0x2c, NULL, 0);
  if (fflush(h.f) != 0) h.err = 1;
  if (fclose(h.f) != 0) h.err = 1;
  int64_t written = h.bytes;
  if (h.err) {
    remove(path);
    if (err != NULL && errcap > 0) snprintf(err, errcap, "I/O error writing heap dump file");
    written = 0;
  } else if (bytes_out != NULL) {
    *bytes_out = written;
  }
  hp_strings_free(&h);
  free(h.segment);
  for (int i = 0; i < cs.n; i++) free(cs.items[i].fields);
  free(cs.items);
  free(cs.slots);
  free(objs.items);
  return !h.err;
}
