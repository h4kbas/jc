/* Per-loader method area: class metadata, dispatch tables, constant pools and
 * reflection caches.  Runtime classes are allocated in a loader-owned arena so
 * collecting the defining loader releases all of its VM metadata together. */
#include "jc.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct jc_ma_alloc {
  void *ptr;
  size_t size;
  int32_t kind;
  int32_t _pad;
  struct jc_ma_alloc *next;
};

static pthread_mutex_t g_ma_mu = PTHREAD_MUTEX_INITIALIZER;
static int64_t g_ma_used;
static int64_t g_ma_released;
static int32_t g_ma_allocs;

void jc_method_area_init(jc_method_area *area) {
  if (area == NULL) return;
  memset(area, 0, sizeof *area);
}

void *jc_method_area_alloc(jc_class_meta *meta, int32_t kind, size_t size) {
  if (size == 0) return NULL;
  void *ptr = GC_MALLOC(size);
  if (ptr == NULL) return NULL;
  memset(ptr, 0, size);
  jc_method_area *area = meta != NULL && meta->owner != NULL
                             ? jc_loader_method_area(meta->owner)
                             : NULL;
  if (area == NULL) return ptr;
  jc_ma_alloc *rec = (jc_ma_alloc *)malloc(sizeof(jc_ma_alloc));
  if (rec == NULL) return ptr;
  rec->ptr = ptr;
  rec->size = size;
  rec->kind = kind;
  rec->_pad = 0;
  pthread_mutex_lock(&g_ma_mu);
  rec->next = area->allocs;
  area->allocs = rec;
  area->used_bytes += (int64_t)size;
  area->alloc_count++;
  g_ma_used += (int64_t)size;
  g_ma_allocs++;
  pthread_mutex_unlock(&g_ma_mu);
  return ptr;
}

void jc_method_area_track(jc_class_meta *meta, int32_t kind, void *ptr, size_t size) {
  if (ptr == NULL || size == 0) return;
  jc_method_area *area = meta != NULL && meta->owner != NULL
                             ? jc_loader_method_area(meta->owner)
                             : NULL;
  if (area == NULL) return;
  pthread_mutex_lock(&g_ma_mu);
  for (jc_ma_alloc *e = area->allocs; e != NULL; e = e->next) {
    if (e->ptr == ptr) {
      pthread_mutex_unlock(&g_ma_mu);
      return;
    }
  }
  jc_ma_alloc *rec = (jc_ma_alloc *)malloc(sizeof(jc_ma_alloc));
  if (rec != NULL) {
    rec->ptr = ptr;
    rec->size = size;
    rec->kind = kind;
    rec->_pad = 0;
    rec->next = area->allocs;
    area->allocs = rec;
    area->used_bytes += (int64_t)size;
    area->alloc_count++;
    g_ma_used += (int64_t)size;
    g_ma_allocs++;
  }
  pthread_mutex_unlock(&g_ma_mu);
}

void jc_method_area_release(jc_method_area *area) {
  if (area == NULL) return;
  pthread_mutex_lock(&g_ma_mu);
  jc_ma_alloc *rec = area->allocs;
  while (rec != NULL) {
    jc_ma_alloc *next = rec->next;
    if (rec->ptr != NULL && rec->size > 0) memset(rec->ptr, 0, rec->size);
    g_ma_used -= (int64_t)rec->size;
    if (g_ma_used < 0) g_ma_used = 0;
    g_ma_released += (int64_t)rec->size;
    if (g_ma_allocs > 0) g_ma_allocs--;
    area->used_bytes -= (int64_t)rec->size;
    if (area->used_bytes < 0) area->used_bytes = 0;
    if (area->alloc_count > 0) area->alloc_count--;
    free(rec);
    rec = next;
  }
  area->allocs = NULL;
  area->used_bytes = 0;
  area->alloc_count = 0;
  pthread_mutex_unlock(&g_ma_mu);
}

void jc_method_area_register_canonical(jc_class *cls) {
  if (cls == NULL) return;
  int64_t bytes = (int64_t)sizeof(jc_class);
  if (cls->vtable != NULL && cls->vtable_len > 0) {
    bytes += (int64_t)sizeof(void *) * (int64_t)cls->vtable_len;
  }
  if (cls->ifaces != NULL && cls->iface_count > 0) {
    bytes += (int64_t)sizeof(jc_iface_map) * (int64_t)cls->iface_count;
    for (int32_t i = 0; i < cls->iface_count; i++) {
      const jc_iface_map *m = &cls->ifaces[i];
      if (m->methods != NULL && m->count > 0) {
        bytes += (int64_t)sizeof(jc_iface_method) * (int64_t)m->count;
      }
    }
  }
  if (cls->cp != NULL) {
    bytes += (int64_t)sizeof(jc_cp_info);
    if (cls->cp->count > 0) {
      bytes += (int64_t)sizeof(jc_cp_entry) * (int64_t)cls->cp->count;
    }
  }
  pthread_mutex_lock(&g_ma_mu);
  g_ma_used += bytes;
  pthread_mutex_unlock(&g_ma_mu);
}

int64_t jc_method_area_used_bytes(void) {
  pthread_mutex_lock(&g_ma_mu);
  int64_t n = g_ma_used;
  pthread_mutex_unlock(&g_ma_mu);
  return n;
}

int64_t jc_method_area_released_bytes(void) {
  pthread_mutex_lock(&g_ma_mu);
  int64_t n = g_ma_released;
  pthread_mutex_unlock(&g_ma_mu);
  return n;
}

int64_t jc_method_area_alloc_count(void) {
  pthread_mutex_lock(&g_ma_mu);
  int64_t n = g_ma_allocs;
  pthread_mutex_unlock(&g_ma_mu);
  return n;
}

jc_const_pool *jc_method_area_const_pool(jc_class *cls) {
  if (cls == NULL) return NULL;
  jc_class_meta *meta = jc_class_meta_for(cls, 1);
  if (meta == NULL) return NULL;
  if (meta->cpool != NULL) return meta->cpool;
  const jc_cp_info *info = cls->cp != NULL ? cls->cp : meta->cp_source;
  if (info == NULL) return NULL;
  jc_const_pool *cp = (jc_const_pool *)jc_method_area_alloc(
      meta, JC_MA_CONSTANT_POOL, sizeof(jc_const_pool));
  if (cp == NULL) return NULL;
  cp->info = info;
  cp->count = info->count;
  if (info->count > 0 && info->entries != NULL) {
    size_t bytes = sizeof(jc_cp_entry) * (size_t)info->count;
    cp->entries = (jc_cp_entry *)jc_method_area_alloc(
        meta, JC_MA_CONSTANT_POOL, bytes);
    if (cp->entries != NULL)
      memcpy(cp->entries, info->entries, bytes);
  }
  meta->cpool = cp;
  return cp;
}

const jc_cp_entry *jc_method_area_cp_entry(jc_class *cls, int32_t index) {
  jc_const_pool *cp = jc_method_area_const_pool(cls);
  if (cp == NULL || cp->entries == NULL) return NULL;
  for (int32_t i = 0; i < cp->count; i++) {
    if (cp->entries[i].index == index) return &cp->entries[i];
  }
  return NULL;
}
