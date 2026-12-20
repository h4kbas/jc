/* java.lang.foreign: Linker, MemorySegment, Arena, layouts, downcalls and
 * upcall stubs. Downcalls use the portable C ABI bridge (jc_abi_call) and
 * upcalls use a small executable trampoline on the host ABI. */
#include "jc.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

#ifndef GC_MALLOC
#define GC_MALLOC(n) calloc(1, (n))
#define GC_FREE(p) free(p)
#endif

#define FFM_MAX_ARGS 32
#define FFM_HOST_BIG 0
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#undef FFM_HOST_BIG
#define FFM_HOST_BIG 1
#endif

int64_t jc_ffm_layout_const(int32_t id);
int64_t jc_ffm_arena_global(void);

static void ffm_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static char *ffm_utf8(int64_t s) {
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

static int64_t ffm_str(const char *s) {
  if (s == NULL) return 0;
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static int64_t ffm_obj(const char *cls, void *state) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(void **)((char *)o + 8) = state;
  return (int64_t)(intptr_t)o;
}

static void *ffm_state(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(void **)((char *)(intptr_t)obj + 8);
}

static jc_array *ffm_arr(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return (jc_array *)(intptr_t)obj;
}

static int32_t ffm_is_subclass(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->name != NULL && strcmp(c->name, name) == 0) return 1;
    if (c->interfaces != NULL) {
      for (int32_t i = 0; i < c->interfaces_count; i++) {
        jc_class *in = (jc_class *)c->interfaces[i];
        if (in != NULL && in->name != NULL && strcmp(in->name, name) == 0) return 1;
      }
    }
  }
  return 0;
}

static int64_t ffm_box_prim(char k, int64_t raw) {
  jc_class *bk = NULL;
  switch (k) {
    case 'Z': bk = jc_class_for_name("java/lang/Boolean"); raw = raw != 0 ? 1 : 0; break;
    case 'B': bk = jc_class_for_name("java/lang/Byte"); break;
    case 'C': bk = jc_class_for_name("java/lang/Character"); break;
    case 'S': bk = jc_class_for_name("java/lang/Short"); break;
    case 'I': bk = jc_class_for_name("java/lang/Integer"); break;
    case 'J': bk = jc_class_for_name("java/lang/Long"); break;
    case 'F': bk = jc_class_for_name("java/lang/Float"); break;
    case 'D': bk = jc_class_for_name("java/lang/Double"); break;
  }
  if (bk == NULL) return raw;
  return jc_box(bk, raw);
}

static int64_t ffm_make_list(void) {
  jc_class *lc = jc_class_for_name("java/util/ArrayList");
  jc_object *o = (jc_object *)jc_alloc(lc);
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static int64_t ffm_make_array(const char *cls, int32_t n, int32_t esize) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("[Ljava/lang/Object;");
  return (int64_t)(intptr_t)jc_newarray(k, n, esize);
}

/* ------------------------------------------------------------- layouts */

typedef struct FfmLayout {
  int32_t kind;    /* 0 value, 1 sequence, 2 struct, 3 union, 4 padding */
  int32_t carrier; /* Z B C S I J F D A */
  int64_t size;
  int64_t align;
  int32_t big_endian;
  char *name;
  const char *cls;
  int64_t self_obj;
  struct FfmLayout *elem;
  int64_t elem_obj;
  int64_t count;
  struct FfmLayout **members;
  int64_t *member_objs;
  int64_t *offsets;
  int32_t nmembers;
  struct FfmLayout *target;
  int64_t target_obj;
  int32_t has_target;
} FfmLayout;

static FfmLayout *ffm_layout_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  FfmLayout *l = (FfmLayout *)ffm_state(obj);
  if (l == NULL) jc_throw_null();
  return l;
}

static const char *ffm_carrier_class(int32_t carrier) {
  switch (carrier) {
    case 'Z': return "java/lang/foreign/ValueLayout$OfBoolean";
    case 'B': return "java/lang/foreign/ValueLayout$OfByte";
    case 'C': return "java/lang/foreign/ValueLayout$OfChar";
    case 'S': return "java/lang/foreign/ValueLayout$OfShort";
    case 'I': return "java/lang/foreign/ValueLayout$OfInt";
    case 'J': return "java/lang/foreign/ValueLayout$OfLong";
    case 'F': return "java/lang/foreign/ValueLayout$OfFloat";
    case 'D': return "java/lang/foreign/ValueLayout$OfDouble";
    case 'A': return "java/lang/foreign/AddressLayout";
  }
  return "java/lang/foreign/MemoryLayout";
}

static int64_t ffm_layout_wrap(FfmLayout *l) {
  int64_t obj = ffm_obj(l->cls != NULL ? l->cls : "java/lang/foreign/MemoryLayout", l);
  l->self_obj = obj;
  return obj;
}

static FfmLayout *ffm_layout_alloc(int32_t kind, int32_t carrier, int64_t size,
                                   int64_t align) {
  FfmLayout *l = (FfmLayout *)GC_MALLOC(sizeof(FfmLayout));
  memset(l, 0, sizeof *l);
  l->kind = kind;
  l->carrier = carrier;
  l->size = size;
  l->align = align > 0 ? align : 1;
  l->big_endian = FFM_HOST_BIG;
  if (kind == 0) l->cls = ffm_carrier_class(carrier);
  else if (kind == 1) l->cls = "java/lang/foreign/SequenceLayout";
  else if (kind == 2) l->cls = "java/lang/foreign/StructLayout";
  else if (kind == 3) l->cls = "java/lang/foreign/UnionLayout";
  else l->cls = "java/lang/foreign/PaddingLayout";
  return l;
}

static FfmLayout *ffm_layout_clone(const FfmLayout *src) {
  FfmLayout *l = (FfmLayout *)GC_MALLOC(sizeof(FfmLayout));
  *l = *src;
  l->self_obj = 0;
  return l;
}

static int64_t ffm_align_up(int64_t v, int64_t a) {
  if (a <= 1) return v;
  int64_t rem = v % a;
  return rem == 0 ? v : v + (a - rem);
}

static int32_t ffm_pow2(int64_t v) {
  return v > 0 && (v & (v - 1)) == 0;
}

int64_t jc_ffm_optional_orElseThrow(int64_t obj, int64_t supplier) {
  if (obj == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)obj + 8);
  if (v != 0) return v;
  if (supplier == 0) jc_throw_null();
  jc_class *iface = jc_class_for_name("java/util/function/Supplier");
  void *fn = jc_itab_lookup(jc_class_of(supplier), iface, "get", "()Ljava/lang/Object;");
  jc_class *se = jc_class_for_name("java/util/NoSuchElementException");
  /* Throw the supplier's exception if it produced one, else NoSuchElement. */
  int64_t args[1] = {supplier};
  int64_t res = 0, ex = 0;
  int rc = jc_java_call_caught(fn, 1, args, 1, &res, &ex);
  if (rc == 1 && ex != 0) jc_throw(ex);
  if (rc == 0 && res != 0) jc_throw(res);
  jc_throw_class(se, "No value present");
  return 0;
}

int64_t jc_ffm_layout_const(int32_t id) {
  static int64_t cache[16];
  if (id < 0 || id >= 16) id = 0;
  if (cache[id] != 0) return cache[id];
  static const int32_t carriers[16] = {
      'A', 'B', 'Z', 'C', 'S', 'I', 'J', 'F', 'D',
      'A', 'C', 'S', 'I', 'J', 'F', 'D'};
  static const int64_t sizes[16] = {8, 1, 1, 2, 2, 4, 8, 4, 8,
                                    8, 2, 2, 4, 8, 4, 8};
  int32_t unaligned = id >= 9;
  int64_t sz = sizes[id];
  int64_t al = unaligned ? 1 : sz;
  FfmLayout *l = ffm_layout_alloc(0, carriers[id], sz, al);
  cache[id] = ffm_layout_wrap(l);
  return cache[id];
}

/* -------------------------------------------------------------- arenas */

typedef struct FfmFree {
  void *ptr;
  size_t map_size;
  int32_t kind; /* 0 free, 1 munmap, 2 dlclose */
  struct FfmFree *next;
} FfmFree;

typedef struct FfmUpcall FfmUpcall;
static void ffm_arena_finalizer(void *obj, void *cd);
static void ffm_upcalls_release(FfmUpcall *u);

typedef struct FfmArena {
  int32_t kind; /* 0 auto, 1 global, 2 confined, 3 shared */
  int32_t alive;
  pthread_t owner;
  pthread_mutex_t lock;
  FfmFree *frees;
  FfmUpcall *upcalls; /* executable upcall closures rooted by the arena */
  int64_t scope_obj;
} FfmArena;

typedef struct FfmAllocator {
  int32_t kind; /* 0 slicing, 1 prefix */
  int64_t seg_obj;
  int64_t cursor;
} FfmAllocator;

static FfmArena *g_global_arena;
static int64_t g_global_arena_obj;
static int64_t g_global_scope_obj;

static FfmArena *ffm_arena_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  FfmArena *a = (FfmArena *)ffm_state(obj);
  if (a == NULL) jc_throw_null();
  return a;
}

static FfmArena *ffm_arena_new(int32_t kind) {
  FfmArena *a = (FfmArena *)GC_MALLOC(sizeof(FfmArena));
  memset(a, 0, sizeof *a);
  a->kind = kind;
  a->alive = 1;
  pthread_mutex_init(&a->lock, NULL);
  a->owner = pthread_self();
#ifndef JC_NO_GC
  GC_register_finalizer_no_order(a, ffm_arena_finalizer, NULL, NULL, NULL);
#endif
  return a;
}

static int64_t ffm_arena_wrap(FfmArena *a) {
  return ffm_obj("java/lang/foreign/Arena", a);
}

static int64_t ffm_arena_scope(int64_t arena_obj) {
  FfmArena *a = ffm_arena_of(arena_obj);
  if (a->scope_obj == 0) a->scope_obj = ffm_obj("java/lang/foreign/MemorySegment$Scope", a);
  return a->scope_obj;
}

static FfmArena *ffm_global_arena(void) {
  if (g_global_arena == NULL) {
    g_global_arena = ffm_arena_new(1);
    g_global_arena_obj = ffm_arena_wrap(g_global_arena);
    g_global_scope_obj = ffm_obj("java/lang/foreign/MemorySegment$Scope", g_global_arena);
    g_global_arena->scope_obj = g_global_scope_obj;
  }
  return g_global_arena;
}

static void ffm_arena_check(FfmArena *a) {
  if (a == NULL) return;
  pthread_mutex_lock(&a->lock);
  int32_t alive = a->alive;
  int32_t kind = a->kind;
  pthread_t owner = a->owner;
  pthread_mutex_unlock(&a->lock);
  if (!alive) ffm_throw("java/lang/IllegalStateException", "Already closed");
  if (kind == 2 && !pthread_equal(owner, pthread_self()))
    ffm_throw("java/lang/IllegalStateException", "Wrong thread");
}

static void ffm_arena_track(FfmArena *a, void *ptr, size_t map_size, int32_t kind) {
  if (a == NULL) return;
  FfmFree *f = (FfmFree *)calloc(1, sizeof(FfmFree));
  f->ptr = ptr;
  f->map_size = map_size;
  f->kind = kind;
  pthread_mutex_lock(&a->lock);
  f->next = a->frees;
  a->frees = f;
  pthread_mutex_unlock(&a->lock);
}

static void *ffm_arena_alloc_bytes(FfmArena *a, int64_t size, int64_t align,
                                   int32_t *err) {
  if (err) *err = 0;
  if (a != NULL) ffm_arena_check(a);
  if (size < 0) {
    ffm_throw("java/lang/IllegalArgumentException", "Negative allocation size");
    if (err) *err = 1;
    return NULL;
  }
  if (align <= 0 || !ffm_pow2(align)) {
    ffm_throw("java/lang/IllegalArgumentException", "Invalid alignment");
    if (err) *err = 1;
    return NULL;
  }
  if (align < 8) align = 8;
  size_t sz = (size_t)size;
  void *raw = NULL;
  int32_t kind = a == NULL ? 0 : a->kind;
  if (kind == 0 || kind == 1 || a == NULL) {
    raw = GC_MALLOC(sz + (size_t)align + 16);
    if (raw == NULL) {
      ffm_throw("java/lang/OutOfMemoryError", "Foreign allocation");
      if (err) *err = 1;
      return NULL;
    }
    uintptr_t p = ((uintptr_t)raw + 15) & ~(uintptr_t)15;
    if (align > 16) p = (p + (uintptr_t)align - 1) & ~((uintptr_t)align - 1);
    memset((void *)p, 0, sz);
    return (void *)p;
  }
  raw = calloc(1, sz + (size_t)align + sizeof(void *));
  if (raw == NULL) {
    ffm_throw("java/lang/OutOfMemoryError", "Foreign allocation");
    if (err) *err = 1;
    return NULL;
  }
  uintptr_t base = (uintptr_t)raw + sizeof(void *);
  uintptr_t p = (base + (uintptr_t)align - 1) & ~((uintptr_t)align - 1);
  ffm_arena_track(a, raw, 0, 0);
  return (void *)p;
}

/* ----------------------------------------------------------- segments */

typedef struct FfmSegment {
  uint8_t *base; /* data address for access; NULL for NULL segment */
  int64_t size;
  int64_t heap_obj;
  FfmArena *arena;
  int32_t readonly;
  int32_t is_native;
  int32_t is_heap;
  int32_t is_null;
  int64_t target_obj;
} FfmSegment;

static FfmSegment *ffm_seg_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  FfmSegment *s = (FfmSegment *)ffm_state(obj);
  if (s == NULL) jc_throw_null();
  return s;
}

static int64_t ffm_seg_wrap(FfmSegment *s) {
  return ffm_obj("java/lang/foreign/MemorySegment", s);
}

static FfmSegment *ffm_seg_new(uint8_t *base, int64_t size, int64_t heap_obj,
                               FfmArena *arena, int32_t is_native,
                               int32_t is_heap, int32_t readonly) {
  FfmSegment *s = (FfmSegment *)GC_MALLOC(sizeof(FfmSegment));
  memset(s, 0, sizeof *s);
  s->base = base;
  s->size = size;
  s->heap_obj = heap_obj;
  s->arena = arena;
  s->is_native = is_native;
  s->is_heap = is_heap;
  s->readonly = readonly;
  return s;
}

static int64_t ffm_seg_new_obj(uint8_t *base, int64_t size, int64_t heap_obj,
                               FfmArena *arena, int32_t is_native,
                               int32_t is_heap, int32_t readonly) {
  return ffm_seg_wrap(ffm_seg_new(base, size, heap_obj, arena, is_native, is_heap, readonly));
}

static void ffm_seg_check(FfmSegment *s, int64_t off, int64_t len, int32_t writing) {
  if (s == NULL) jc_throw_null();
  if (s->arena != NULL) ffm_arena_check(s->arena);
  if (writing && s->readonly)
    ffm_throw("java/lang/UnsupportedOperationException", "Segment is read-only");
  if (off < 0 || len < 0 || off > s->size || len > s->size - off) {
    char msg[256];
    snprintf(msg, sizeof msg, "Out of bound access: size=%lld offset=%lld length=%lld",
             (long long)s->size, (long long)off, (long long)len);
    ffm_throw("java/lang/IndexOutOfBoundsException", msg);
  }
}

static uint8_t *ffm_seg_ptr(FfmSegment *s, int64_t off, int64_t len, int32_t writing) {
  ffm_seg_check(s, off, len, writing);
  if (s->base == NULL) {
    if (len == 0) return NULL;
    ffm_throw("java/lang/IndexOutOfBoundsException", "Null address segment");
  }
  return s->base + off;
}

static int64_t ffm_seg_raw_address(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->arena != NULL) ffm_arena_check(s->arena);
  if (s->is_heap && s->size > 0)
    ffm_throw("java/lang/IllegalArgumentException", "Heap segment not allowed");
  return (int64_t)(intptr_t)s->base;
}

static int32_t ffm_scope_alive_of(FfmSegment *s) {
  if (s == NULL) return 0;
  if (s->arena == NULL) return 1;
  pthread_mutex_lock(&s->arena->lock);
  int32_t alive = s->arena->alive;
  pthread_mutex_unlock(&s->arena->lock);
  return alive;
}

static int64_t ffm_seg_from_address_len(uint64_t addr, int64_t size) {
  FfmArena *g = ffm_global_arena();
  return ffm_seg_new_obj((uint8_t *)(uintptr_t)addr, size, 0, g, 1, 0, 0);
}

int64_t jc_ffm_null_segment(void) {
  static int64_t null_obj;
  if (null_obj != 0) return null_obj;
  FfmSegment *s = ffm_seg_new(NULL, 0, 0, ffm_global_arena(), 1, 0, 0);
  s->is_null = 1;
  null_obj = ffm_seg_wrap(s);
  return null_obj;
}

static uint64_t ffm_load_bytes(const uint8_t *p, int n) {
  uint64_t v = 0;
  if (n > 8) n = 8;
  memcpy(&v, p, (size_t)n);
  return v;
}

static void ffm_store_bytes(uint8_t *p, uint64_t v, int n) {
  if (n > 8) n = 8;
  memcpy(p, &v, (size_t)n);
}

static uint64_t ffm_bswap(uint64_t v, int n) {
  uint64_t out = 0;
  for (int i = 0; i < n; i++) {
    out <<= 8;
    out |= (v >> (i * 8)) & 0xff;
  }
  return out;
}

static uint64_t ffm_layout_load(const FfmLayout *l, const uint8_t *p) {
  int n = 0;
  switch (l->carrier) {
    case 'Z': case 'B': n = 1; break;
    case 'C': case 'S': n = 2; break;
    case 'I': case 'F': n = 4; break;
    case 'J': case 'D': case 'A': n = 8; break;
    default: n = (int)l->size; break;
  }
  if (n <= 0 || n > 8) n = (int)l->size;
  if (n > 8) n = 8;
  uint64_t v = ffm_load_bytes(p, n);
  if ((l->big_endian != 0) != (FFM_HOST_BIG != 0)) v = ffm_bswap(v, n);
  return v;
}

static void ffm_layout_store(const FfmLayout *l, uint8_t *p, uint64_t v) {
  int n = 0;
  switch (l->carrier) {
    case 'Z': n = 1; if (v != 0) v = 1; break;
    case 'B': n = 1; break;
    case 'C': case 'S': n = 2; break;
    case 'I': case 'F': n = 4; break;
    case 'J': case 'D': case 'A': n = 8; break;
    default: n = (int)l->size; break;
  }
  if (n <= 0) n = (int)l->size;
  if (n > 8) n = 8;
  if ((l->big_endian != 0) != (FFM_HOST_BIG != 0)) v = ffm_bswap(v, n);
  ffm_store_bytes(p, v, n);
}

static const char *ffm_layout_str(const FfmLayout *l, char *buf, size_t cap, int depth);
static void ffm_layout_append(const FfmLayout *l, char *buf, size_t cap, size_t *pos, int depth) {
  if (*pos >= cap) return;
  if (depth > 16) {
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "...");
    return;
  }
  if (l->name != NULL && l->name[0] != '\0') {
    int n = snprintf(buf + *pos, cap - *pos, "%s", l->name);
    if (n > 0) *pos += (size_t)n;
    return;
  }
  if (l->kind == 0) {
    if (l->align < l->size) {
      *pos += (size_t)snprintf(buf + *pos, cap - *pos, "%lld%%",
                               (long long)l->align);
    }
    char c = l->carrier == 'A' ? 'a' : (char)(l->carrier | 0x20);
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "%c%lld", c, (long long)l->size);
    return;
  }
  if (l->kind == 4) {
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "x%lld", (long long)l->size);
    return;
  }
  if (l->kind == 1) {
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "[");
    if (l->count < 0) *pos += (size_t)snprintf(buf + *pos, cap - *pos, "*");
    else *pos += (size_t)snprintf(buf + *pos, cap - *pos, "%lld", (long long)l->count);
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, ":");
    if (l->elem != NULL) ffm_layout_append(l->elem, buf, cap, pos, depth + 1);
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "]");
    return;
  }
  const char *sep = l->kind == 3 ? "|" : "";
  *pos += (size_t)snprintf(buf + *pos, cap - *pos, "[");
  for (int32_t i = 0; i < l->nmembers; i++) {
    if (i > 0 && sep[0] != '\0') *pos += (size_t)snprintf(buf + *pos, cap - *pos, "%s", sep);
    if (l->members != NULL && l->members[i] != NULL)
      ffm_layout_append(l->members[i], buf, cap, pos, depth + 1);
  }
  *pos += (size_t)snprintf(buf + *pos, cap - *pos, "]");
}

static const char *ffm_layout_str(const FfmLayout *l, char *buf, size_t cap, int depth) {
  size_t pos = 0;
  if (buf == NULL || cap == 0) return "";
  buf[0] = '\0';
  ffm_layout_append(l, buf, cap, &pos, depth);
  return buf;
}

static int ffm_layout_equal_rec(const FfmLayout *a, const FfmLayout *b, int depth) {
  if (a == b) return 1;
  if (a == NULL || b == NULL || depth > 16) return 0;
  if (a->kind != b->kind || a->carrier != b->carrier || a->size != b->size ||
      a->align != b->align || a->big_endian != b->big_endian ||
      a->count != b->count || a->nmembers != b->nmembers)
    return 0;
  const char *na = a->name != NULL ? a->name : "";
  const char *nb = b->name != NULL ? b->name : "";
  if (strcmp(na, nb) != 0) return 0;
  if (!ffm_layout_equal_rec(a->elem, b->elem, depth + 1)) return 0;
  if (!ffm_layout_equal_rec(a->target, b->target, depth + 1)) return 0;
  for (int32_t i = 0; i < a->nmembers; i++) {
    if (!ffm_layout_equal_rec(a->members[i], b->members[i], depth + 1)) return 0;
  }
  return 1;
}

static int32_t ffm_layout_hash_rec(const FfmLayout *l, int depth) {
  if (l == NULL || depth > 16) return 0;
  uint32_t h = 2166136261u;
  const char *s = l->cls != NULL ? l->cls : "";
  for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
  const char *n = l->name != NULL ? l->name : "";
  for (; *n; n++) h = (h ^ (uint8_t)*n) * 16777619u;
  h = (h ^ (uint32_t)l->kind) * 16777619u;
  h = (h ^ (uint32_t)l->carrier) * 16777619u;
  h = (h ^ (uint32_t)l->size) * 16777619u;
  h = (h ^ (uint32_t)l->align) * 16777619u;
  h = (h ^ (uint32_t)l->count) * 16777619u;
  h = (h ^ (uint32_t)(l->big_endian != 0)) * 16777619u;
  h = (h ^ (uint32_t)ffm_layout_hash_rec(l->elem, depth + 1)) * 16777619u;
  h = (h ^ (uint32_t)ffm_layout_hash_rec(l->target, depth + 1)) * 16777619u;
  for (int32_t i = 0; i < l->nmembers; i++)
    h = (h ^ (uint32_t)ffm_layout_hash_rec(l->members[i], depth + 1)) * 16777619u;
  return (int32_t)h;
}

static int64_t ffm_opt_layout(int64_t v) {
  return v != 0 ? jc_optional_of(v) : jc_optional_empty();
}

int32_t jc_ffm_layout_equals(int64_t obj, int64_t other) {
  if (obj == other) return 1;
  if (other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || ok->name == NULL || strncmp(ok->name, "java/lang/foreign/", 18) != 0)
    return 0;
  if (strstr(ok->name, "Layout") == NULL) return 0;
  FfmLayout *a = ffm_layout_of(obj);
  FfmLayout *b = ffm_layout_of(other);
  return ffm_layout_equal_rec(a, b, 0);
}

int32_t jc_ffm_layout_hash(int64_t obj) {
  return ffm_layout_hash_rec(ffm_layout_of(obj), 0);
}

int64_t jc_ffm_layout_to_string(int64_t obj) {
  char buf[2048];
  ffm_layout_str(ffm_layout_of(obj), buf, sizeof buf, 0);
  if (ffm_layout_of(obj)->name != NULL && ffm_layout_of(obj)->name[0] != '\0') {
    char named[2304];
    char base[2048];
    FfmLayout *l = ffm_layout_of(obj);
    char *saved = l->name;
    l->name = NULL;
    ffm_layout_str(l, base, sizeof base, 0);
    l->name = saved;
    snprintf(named, sizeof named, "%s(%s)", base, l->name);
    return ffm_str(named);
  }
  return ffm_str(buf);
}



int64_t jc_ffm_layout_size(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->size < 0) ffm_throw("java/lang/UnsupportedOperationException", "Unbounded layout");
  return l->size;
}

int64_t jc_ffm_layout_align(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  return l->align;
}

int64_t jc_ffm_layout_name(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->name == NULL) return jc_optional_empty();
  return jc_optional_of(ffm_str(l->name));
}

int64_t jc_ffm_layout_with_name(int64_t obj, int64_t name) {
  FfmLayout *src = ffm_layout_of(obj);
  if (name == 0) jc_throw_null();
  FfmLayout *l = ffm_layout_clone(src);
  char *u = ffm_utf8(name);
  size_t n = strlen(u);
  l->name = (char *)GC_MALLOC(n + 1);
  memcpy(l->name, u, n + 1);
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_layout_without_name(int64_t obj) {
  FfmLayout *src = ffm_layout_of(obj);
  if (src->name == NULL) return obj;
  FfmLayout *l = ffm_layout_clone(src);
  l->name = NULL;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_layout_with_align(int64_t obj, int64_t align) {
  FfmLayout *src = ffm_layout_of(obj);
  if (align <= 0 || !ffm_pow2(align))
    ffm_throw("java/lang/IllegalArgumentException", "Invalid alignment constraint");
  FfmLayout *l = ffm_layout_clone(src);
  l->align = align;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_layout_order(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->kind != 0) ffm_throw("java/lang/UnsupportedOperationException", "Not a value layout");
  return jc_byteorder_const(l->big_endian ? 0 : 1);
}

int64_t jc_ffm_layout_with_order(int64_t obj, int64_t order) {
  FfmLayout *src = ffm_layout_of(obj);
  if (order == 0) jc_throw_null();
  FfmLayout *l = ffm_layout_clone(src);
  l->big_endian = jc_byteorder_le(order) ? 0 : 1;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_layout_carrier(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->kind != 0) ffm_throw("java/lang/UnsupportedOperationException", "Not a value layout");
  const char *cn = NULL;
  switch (l->carrier) {
    case 'Z': cn = "boolean"; break;
    case 'B': cn = "byte"; break;
    case 'C': cn = "char"; break;
    case 'S': cn = "short"; break;
    case 'I': cn = "int"; break;
    case 'J': cn = "long"; break;
    case 'F': cn = "float"; break;
    case 'D': cn = "double"; break;
    case 'A': cn = "java/lang/foreign/MemorySegment"; break;
    default: cn = "java/lang/Object"; break;
  }
  return (int64_t)(intptr_t)jc_class_for_name(cn);
}

int64_t jc_ffm_layout_array_vh(int64_t obj, int64_t dims) {
  (void)obj;
  (void)dims;
  ffm_throw("java/lang/UnsupportedOperationException", "arrayElementVarHandle not implemented");
  return 0;
}

int64_t jc_ffm_address_with_target(int64_t obj, int64_t target) {
  FfmLayout *src = ffm_layout_of(obj);
  FfmLayout *tgt = ffm_layout_of(target);
  if (src->carrier != 'A') ffm_throw("java/lang/IllegalArgumentException", "Not an address layout");
  FfmLayout *l = ffm_layout_clone(src);
  l->target = tgt;
  l->target_obj = target;
  l->has_target = 1;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_address_without_target(int64_t obj) {
  FfmLayout *src = ffm_layout_of(obj);
  FfmLayout *l = ffm_layout_clone(src);
  l->target = NULL;
  l->target_obj = 0;
  l->has_target = 0;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_address_target(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  return ffm_opt_layout(l->has_target ? l->target_obj : 0);
}

int64_t jc_ffm_padding_layout(int64_t size) {
  if (size <= 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid padding size");
  FfmLayout *l = ffm_layout_alloc(4, 0, size, 1);
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_sequence_layout(int64_t count, int64_t elem_obj) {
  FfmLayout *elem = ffm_layout_of(elem_obj);
  if (count < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid element count");
  if (count > 0 && (elem->size < 0 || count > INT64_MAX / elem->size))
    ffm_throw("java/lang/IllegalArgumentException", "Sequence size overflow");
  FfmLayout *l = ffm_layout_alloc(1, 0, count == 0 ? 0 : count * elem->size, elem->align);
  l->elem = elem;
  l->elem_obj = elem_obj;
  l->count = count;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_sequence_layout_unbounded(int64_t elem_obj) {
  FfmLayout *elem = ffm_layout_of(elem_obj);
  FfmLayout *l = ffm_layout_alloc(1, 0, -1, elem->align);
  l->elem = elem;
  l->elem_obj = elem_obj;
  l->count = -1;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_sequence_element(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->kind != 1 || l->elem_obj == 0) ffm_throw("java/lang/IllegalArgumentException", "Not a sequence layout");
  return l->elem_obj;
}

int64_t jc_ffm_sequence_count(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->kind != 1) ffm_throw("java/lang/IllegalArgumentException", "Not a sequence layout");
  return l->count;
}

int64_t jc_ffm_sequence_with_count(int64_t obj, int64_t count) {
  FfmLayout *src = ffm_layout_of(obj);
  if (src->kind != 1) ffm_throw("java/lang/IllegalArgumentException", "Not a sequence layout");
  if (count < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid element count");
  FfmLayout *l = ffm_layout_clone(src);
  l->count = count;
  l->size = src->elem != NULL ? count * src->elem->size : 0;
  return ffm_layout_wrap(l);
}

static int64_t ffm_seq_build_dims(FfmLayout *elem, const int64_t *dims, int ndims, int idx) {
  if (idx >= ndims) return elem->self_obj != 0 ? elem->self_obj : ffm_layout_wrap(elem);
  int64_t inner_elem_obj;
  if (idx == ndims - 1) inner_elem_obj = elem->self_obj != 0 ? elem->self_obj : ffm_layout_wrap(elem);
  else inner_elem_obj = ffm_seq_build_dims(elem, dims, ndims, idx + 1);
  return jc_ffm_sequence_layout(dims[idx], inner_elem_obj);
}

int64_t jc_ffm_sequence_reshape(int64_t obj, int64_t dims_arr) {
  FfmLayout *src = ffm_layout_of(obj);
  if (src->kind != 1) ffm_throw("java/lang/IllegalArgumentException", "Not a sequence layout");
  jc_array *a = ffm_arr(dims_arr);
  int32_t n = a->length;
  if (n <= 0) ffm_throw("java/lang/IllegalArgumentException", "Empty reshape");
  int64_t prod = 1;
  int64_t dims[16];
  if (n > 16) ffm_throw("java/lang/IllegalArgumentException", "Too many dimensions");
  for (int32_t i = 0; i < n; i++) {
    dims[i] = *(int64_t *)(a->data + (size_t)i * 8);
    if (dims[i] < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid element count");
    if (dims[i] != 0 && prod > INT64_MAX / dims[i]) dims[i] = 0;
    prod *= dims[i];
  }
  FfmLayout *base = src;
  while (base->kind == 1 && base->elem != NULL) base = base->elem;
  int64_t total = src->count;
  if (src->elem != NULL) total = src->count * src->elem->size;
  (void)total;
  if (prod != 0 && src->count >= 0) {
    int64_t actual = 1;
    FfmLayout *cur = src;
    while (cur->kind == 1) { actual *= cur->count; cur = cur->elem; }
    if (prod != actual)
      ffm_throw("java/lang/IllegalArgumentException", "Cannot reshape sequence");
  }
  return ffm_seq_build_dims(base, dims, n, 0);
}

int64_t jc_ffm_sequence_flatten(int64_t obj) {
  FfmLayout *src = ffm_layout_of(obj);
  if (src->kind != 1) ffm_throw("java/lang/IllegalArgumentException", "Not a sequence layout");
  int64_t count = 1;
  FfmLayout *cur = src;
  while (cur != NULL && cur->kind == 1) {
    if (cur->count < 0) { count = -1; break; }
    if (count > 0) count *= cur->count;
    cur = cur->elem;
  }
  if (cur == NULL) return obj;
  FfmLayout *l = ffm_layout_alloc(1, 0, count < 0 ? -1 : count * cur->size, cur->align);
  l->elem = cur;
  l->elem_obj = cur->self_obj != 0 ? cur->self_obj : ffm_layout_wrap(cur);
  l->count = count;
  return ffm_layout_wrap(l);
}

static int64_t ffm_group_layout(int32_t kind, int64_t arr_obj, const char *cls) {
  jc_array *a = ffm_arr(arr_obj);
  int32_t n = a->length;
  if (n == 0) ffm_throw("java/lang/IllegalArgumentException", "Empty group layout");
  if (n > 256) ffm_throw("java/lang/IllegalArgumentException", "Too many members");
  FfmLayout *l = ffm_layout_alloc(kind, 0, 0, 1);
  l->cls = cls;
  l->nmembers = n;
  l->members = (FfmLayout **)GC_MALLOC(sizeof(FfmLayout *) * (size_t)n);
  l->member_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  l->offsets = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  int64_t off = 0, max_align = 1, max_size = 0;
  for (int32_t i = 0; i < n; i++) {
    int64_t mo = *(int64_t *)(a->data + (size_t)i * 8);
    FfmLayout *m = ffm_layout_of(mo);
    if (m->size < 0) ffm_throw("java/lang/IllegalArgumentException", "Unbounded member layout");
    l->members[i] = m;
    l->member_objs[i] = mo;
    if (m->align > max_align) max_align = m->align;
    if (kind == 2) {
      off = ffm_align_up(off, m->align);
      l->offsets[i] = off;
      if (m->size > INT64_MAX - off) ffm_throw("java/lang/IllegalArgumentException", "Layout size overflow");
      off += m->size;
    } else {
      l->offsets[i] = 0;
      if (m->size > max_size) max_size = m->size;
    }
  }
  l->align = max_align;
  if (kind == 2) l->size = ffm_align_up(off, max_align);
  else l->size = ffm_align_up(max_size, max_align);
  l->cls = cls;
  return ffm_layout_wrap(l);
}

int64_t jc_ffm_struct_layout(int64_t arr) {
  return ffm_group_layout(2, arr, "java/lang/foreign/StructLayout");
}

int64_t jc_ffm_union_layout(int64_t arr) {
  return ffm_group_layout(3, arr, "java/lang/foreign/UnionLayout");
}

int64_t jc_ffm_group_members(int64_t obj) {
  FfmLayout *l = ffm_layout_of(obj);
  if (l->kind != 2 && l->kind != 3)
    ffm_throw("java/lang/IllegalArgumentException", "Not a group layout");
  int64_t list = ffm_make_list();
  for (int32_t i = 0; i < l->nmembers; i++) jc_list_add(list, l->member_objs[i]);
  return list;
}

/* ---------------------------------------------------------- path elements */

typedef struct FfmPath {
  int32_t kind; /* 0 group name, 1 group index, 2 seq any, 3 seq index, 4 seq range, 5 deref */
  char *name;
  int64_t index;
  int64_t start;
  int64_t count;
} FfmPath;

static FfmPath *ffm_path_new(int32_t kind) {
  FfmPath *p = (FfmPath *)GC_MALLOC(sizeof(FfmPath));
  memset(p, 0, sizeof *p);
  p->kind = kind;
  return p;
}

static int64_t ffm_path_wrap(FfmPath *p) {
  return ffm_obj("java/lang/foreign/MemoryLayout$PathElement", p);
}

int64_t jc_ffm_path_group_name(int64_t name) {
  if (name == 0) jc_throw_null();
  FfmPath *p = ffm_path_new(0);
  char *u = ffm_utf8(name);
  p->name = (char *)GC_MALLOC(strlen(u) + 1);
  strcpy(p->name, u);
  return ffm_path_wrap(p);
}

int64_t jc_ffm_path_group_index(int64_t idx) {
  if (idx < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid group index");
  FfmPath *p = ffm_path_new(1);
  p->index = idx;
  return ffm_path_wrap(p);
}

int64_t jc_ffm_path_sequence_any(void) {
  return ffm_path_wrap(ffm_path_new(2));
}

int64_t jc_ffm_path_sequence_index(int64_t idx) {
  if (idx < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid sequence index");
  FfmPath *p = ffm_path_new(3);
  p->index = idx;
  return ffm_path_wrap(p);
}

int64_t jc_ffm_path_sequence_range(int64_t start, int64_t count) {
  if (start < 0 || count <= 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid sequence range");
  FfmPath *p = ffm_path_new(4);
  p->start = start;
  p->count = count;
  return ffm_path_wrap(p);
}

int64_t jc_ffm_path_deref(void) { return ffm_path_wrap(ffm_path_new(5)); }

static int64_t ffm_layout_path(int64_t layout_obj, int64_t path_arr,
                               int32_t want_select, int64_t *out_offset) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  int64_t base_obj = layout_obj;
  int64_t offset = 0;
  jc_array *a = ffm_arr(path_arr);
  for (int32_t i = 0; i < a->length; i++) {
    int64_t po = *(int64_t *)(a->data + (size_t)i * 8);
    FfmPath *p = (FfmPath *)ffm_state(po);
    if (p->kind == 0 || p->kind == 1) {
      if (l->kind != 2 && l->kind != 3)
        ffm_throw("java/lang/IllegalArgumentException", "Not a group layout");
      int32_t idx = -1;
      if (p->kind == 0) {
        for (int32_t j = 0; j < l->nmembers; j++) {
          FfmLayout *m = l->members[j];
          if (m->name != NULL && strcmp(m->name, p->name) == 0) { idx = j; break; }
        }
      } else if (p->index >= 0 && p->index < l->nmembers) {
        idx = (int32_t)p->index;
      }
      if (idx < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid group path element");
      offset += l->offsets[idx];
      l = l->members[idx];
      base_obj = l->self_obj != 0 ? l->self_obj : base_obj;
    } else if (p->kind == 2 || p->kind == 3 || p->kind == 4) {
      if (l->kind != 1) ffm_throw("java/lang/IllegalArgumentException", "Not a sequence layout");
      int64_t idx = p->kind == 3 ? p->index : (p->kind == 4 ? p->start : 0);
      if (l->count >= 0 && (idx < 0 || (p->kind != 2 && idx >= l->count)))
        ffm_throw("java/lang/IllegalArgumentException", "Invalid sequence path element");
      offset += idx * l->elem->size;
      l = l->elem;
      base_obj = l->self_obj != 0 ? l->self_obj : base_obj;
    } else if (p->kind == 5) {
      if (!l->has_target || l->target == NULL)
        ffm_throw("java/lang/IllegalArgumentException", "Layout has no target");
      l = l->target;
      base_obj = l->self_obj != 0 ? l->target_obj : base_obj;
    }
  }
  if (out_offset != NULL) *out_offset = offset;
  if (want_select) return base_obj;
  return offset;
}

int64_t jc_ffm_layout_byte_offset(int64_t layout_obj, int64_t path_arr) {
  int64_t off = 0;
  ffm_layout_path(layout_obj, path_arr, 0, &off);
  return off;
}

int64_t jc_ffm_layout_select(int64_t layout_obj, int64_t path_arr) {
  return ffm_layout_path(layout_obj, path_arr, 1, NULL);
}

int64_t jc_ffm_layout_varhandle(int64_t layout_obj, int64_t path_arr) {
  (void)layout_obj;
  (void)path_arr;
  ffm_throw("java/lang/UnsupportedOperationException", "MemoryLayout.varHandle not implemented");
  return 0;
}

/* ---------------------------------------------------- function descriptors */

typedef struct FfmFuncDesc {
  int64_t ret_obj;
  int64_t *arg_objs;
  int32_t nargs;
} FfmFuncDesc;

static FfmFuncDesc *ffm_fd_of(int64_t ret_obj) {
  FfmFuncDesc *fd = (FfmFuncDesc *)GC_MALLOC(sizeof(FfmFuncDesc));
  fd->ret_obj = ret_obj;
  return fd;
}

static int64_t ffm_fd_wrap(FfmFuncDesc *fd) {
  return ffm_obj("java/lang/foreign/FunctionDescriptor", fd);
}

static int64_t ffm_fd_build(int64_t ret_obj, int64_t args_arr) {
  jc_array *a = ffm_arr(args_arr);
  if (a->length < 0 || a->length > FFM_MAX_ARGS)
    ffm_throw("java/lang/IllegalArgumentException", "Too many arguments");
  FfmFuncDesc *fd = ffm_fd_of(ret_obj);
  fd->nargs = a->length;
  fd->arg_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(fd->nargs > 0 ? fd->nargs : 1));
  for (int32_t i = 0; i < fd->nargs; i++) {
    int64_t lo = *(int64_t *)(a->data + (size_t)i * 8);
    ffm_layout_of(lo);
    fd->arg_objs[i] = lo;
  }
  return ffm_fd_wrap(fd);
}

int64_t jc_ffm_fd_of(int64_t ret_obj, int64_t args_arr) {
  ffm_layout_of(ret_obj);
  return ffm_fd_build(ret_obj, args_arr);
}

int64_t jc_ffm_fd_of_void(int64_t args_arr) {
  return ffm_fd_build(0, args_arr);
}

int64_t jc_ffm_fd_return(int64_t obj) {
  FfmFuncDesc *fd = (FfmFuncDesc *)ffm_state(obj);
  if (fd->ret_obj == 0) return jc_optional_empty();
  return jc_optional_of(fd->ret_obj);
}

int64_t jc_ffm_fd_args(int64_t obj) {
  FfmFuncDesc *fd = (FfmFuncDesc *)ffm_state(obj);
  int64_t list = ffm_make_list();
  for (int32_t i = 0; i < fd->nargs; i++) jc_list_add(list, fd->arg_objs[i]);
  return list;
}

static FfmFuncDesc *ffm_fd_copy(FfmFuncDesc *src, int32_t extra) {
  FfmFuncDesc *fd = (FfmFuncDesc *)GC_MALLOC(sizeof(FfmFuncDesc));
  fd->ret_obj = src->ret_obj;
  fd->nargs = src->nargs + extra;
  fd->arg_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(fd->nargs > 0 ? fd->nargs : 1));
  return fd;
}

int64_t jc_ffm_fd_append(int64_t obj, int64_t arr_obj) {
  FfmFuncDesc *src = (FfmFuncDesc *)ffm_state(obj);
  jc_array *a = ffm_arr(arr_obj);
  if (src->nargs + a->length > FFM_MAX_ARGS)
    ffm_throw("java/lang/IllegalArgumentException", "Too many arguments");
  FfmFuncDesc *fd = ffm_fd_copy(src, a->length);
  for (int32_t i = 0; i < src->nargs; i++) fd->arg_objs[i] = src->arg_objs[i];
  for (int32_t i = 0; i < a->length; i++) {
    int64_t lo = *(int64_t *)(a->data + (size_t)i * 8);
    ffm_layout_of(lo);
    fd->arg_objs[src->nargs + i] = lo;
  }
  return ffm_fd_wrap(fd);
}

int64_t jc_ffm_fd_insert(int64_t obj, int32_t pos, int64_t arr_obj) {
  FfmFuncDesc *src = (FfmFuncDesc *)ffm_state(obj);
  jc_array *a = ffm_arr(arr_obj);
  if (pos < 0 || pos > src->nargs || src->nargs + a->length > FFM_MAX_ARGS)
    ffm_throw("java/lang/IllegalArgumentException", "Invalid insert position");
  FfmFuncDesc *fd = ffm_fd_copy(src, a->length);
  int32_t out = 0;
  for (int32_t i = 0; i < pos; i++) fd->arg_objs[out++] = src->arg_objs[i];
  for (int32_t i = 0; i < a->length; i++) {
    int64_t lo = *(int64_t *)(a->data + (size_t)i * 8);
    ffm_layout_of(lo);
    fd->arg_objs[out++] = lo;
  }
  for (int32_t i = pos; i < src->nargs; i++) fd->arg_objs[out++] = src->arg_objs[i];
  return ffm_fd_wrap(fd);
}

int64_t jc_ffm_fd_change_ret(int64_t obj, int64_t ret_obj) {
  ffm_layout_of(ret_obj);
  FfmFuncDesc *src = (FfmFuncDesc *)ffm_state(obj);
  FfmFuncDesc *fd = ffm_fd_copy(src, 0);
  fd->ret_obj = ret_obj;
  for (int32_t i = 0; i < src->nargs; i++) fd->arg_objs[i] = src->arg_objs[i];
  return ffm_fd_wrap(fd);
}

int64_t jc_ffm_fd_drop_ret(int64_t obj) {
  FfmFuncDesc *src = (FfmFuncDesc *)ffm_state(obj);
  FfmFuncDesc *fd = ffm_fd_copy(src, 0);
  fd->ret_obj = 0;
  for (int32_t i = 0; i < src->nargs; i++) fd->arg_objs[i] = src->arg_objs[i];
  return ffm_fd_wrap(fd);
}

static void ffm_layout_desc(const FfmLayout *l, char *buf, size_t cap, size_t *pos) {
  if (l == NULL) {
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "V");
    return;
  }
  if (l->kind == 0) {
    switch (l->carrier) {
      case 'Z': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "Z"); return;
      case 'B': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "B"); return;
      case 'C': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "C"); return;
      case 'S': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "S"); return;
      case 'I': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "I"); return;
      case 'J': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "J"); return;
      case 'F': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "F"); return;
      case 'D': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "D"); return;
      case 'A': *pos += (size_t)snprintf(buf + *pos, cap - *pos, "Ljava/lang/foreign/MemorySegment;"); return;
    }
  }
  if (l->kind == 4) ffm_throw("java/lang/IllegalArgumentException", "Padding layout in function descriptor");
  *pos += (size_t)snprintf(buf + *pos, cap - *pos, "Ljava/lang/foreign/MemorySegment;");
}

static char *ffm_fd_desc_str(FfmFuncDesc *fd) {
  char buf[2048];
  size_t pos = 0;
  buf[0] = '\0';
  *(&pos) = (size_t)snprintf(buf, sizeof buf, "(");
  for (int32_t i = 0; i < fd->nargs; i++) {
    FfmLayout *l = ffm_layout_of(fd->arg_objs[i]);
    if (l->kind == 0 && l->carrier == 'V')
      ffm_throw("java/lang/IllegalArgumentException", "Void argument layout");
    ffm_layout_desc(l, buf, sizeof buf, &pos);
  }
  pos += (size_t)snprintf(buf + pos, sizeof buf - pos, ")");
  if (fd->ret_obj != 0) ffm_layout_desc(ffm_layout_of(fd->ret_obj), buf, sizeof buf, &pos);
  else pos += (size_t)snprintf(buf + pos, sizeof buf - pos, "V");
  size_t n = strlen(buf);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, buf, n + 1);
  return out;
}

int64_t jc_ffm_fd_to_mt(int64_t obj) {
  FfmFuncDesc *fd = (FfmFuncDesc *)ffm_state(obj);
  char *desc = ffm_fd_desc_str(fd);
  return jc_mt_from_desc(ffm_str(desc), 0);
}

/* --------------------------------------------------------------- options */

typedef struct FfmOption {
  int32_t kind; /* 0 firstVariadicArg, 1 captureCallState, 2 trivial */
  int32_t index;
} FfmOption;

int64_t jc_ffm_option_first_variadic(int32_t idx) {
  if (idx < 0) ffm_throw("java/lang/IllegalArgumentException", "Invalid variadic index");
  FfmOption *o = (FfmOption *)GC_MALLOC(sizeof(FfmOption));
  o->kind = 0;
  o->index = idx;
  return ffm_obj("java/lang/foreign/Linker$Option", o);
}

int64_t jc_ffm_option_capture(int64_t arr) {
  (void)arr;
  FfmOption *o = (FfmOption *)GC_MALLOC(sizeof(FfmOption));
  o->kind = 1;
  return ffm_obj("java/lang/foreign/Linker$Option", o);
}

int64_t jc_ffm_option_capture_layout(void) {
  ffm_throw("java/lang/UnsupportedOperationException", "captureStateLayout not implemented");
  return 0;
}

int64_t jc_ffm_option_trivial(void) {
  FfmOption *o = (FfmOption *)GC_MALLOC(sizeof(FfmOption));
  o->kind = 2;
  return ffm_obj("java/lang/foreign/Linker$Option", o);
}

static int32_t ffm_options_nfixed(int64_t opts_arr) {
  int32_t nfixed = -1;
  if (opts_arr == 0) return nfixed;
  jc_array *a = ffm_arr(opts_arr);
  for (int32_t i = 0; i < a->length; i++) {
    int64_t oo = *(int64_t *)(a->data + (size_t)i * 8);
    if (oo == 0) continue;
    FfmOption *o = (FfmOption *)ffm_state(oo);
    if (o != NULL && o->kind == 0) nfixed = o->index;
  }
  return nfixed;
}

/* ------------------------------------------------------- ABI layout types */

static jc_abi_kind ffm_abi_scalar_kind(int32_t carrier) {
  switch (carrier) {
    case 'Z': return JC_ABI_U8;
    case 'B': return JC_ABI_I8;
    case 'C': return JC_ABI_U16;
    case 'S': return JC_ABI_I16;
    case 'I': return JC_ABI_I32;
    case 'J': return JC_ABI_I64;
    case 'F': return JC_ABI_F32;
    case 'D': return JC_ABI_F64;
    case 'A': return JC_ABI_PTR;
  }
  return JC_ABI_PTR;
}

typedef struct FfmAbiBuild {
  jc_abi_field fields[16];
  int nfields;
} FfmAbiBuild;

static void ffm_abi_flatten(const FfmLayout *l, int64_t base, FfmAbiBuild *b) {
  if (l == NULL) return;
  if (l->kind == 0) {
    if (b->nfields < 16) {
      jc_abi_field *f = &b->fields[b->nfields++];
      f->offset = (uint16_t)base;
      f->kind = ffm_abi_scalar_kind(l->carrier);
      f->size = (uint16_t)l->size;
    }
    return;
  }
  if (l->kind == 1) {
    for (int64_t i = 0; i < l->count && b->nfields < 16; i++) {
      ffm_abi_flatten(l->elem, base + i * l->elem->size, b);
    }
    return;
  }
  if (l->kind == 2 || l->kind == 3) {
    for (int32_t i = 0; i < l->nmembers && b->nfields < 16; i++) {
      ffm_abi_flatten(l->members[i], base + (l->kind == 2 ? l->offsets[i] : 0), b);
    }
    return;
  }
  /* padding skipped */
}

static void ffm_layout_to_abi(const FfmLayout *l, jc_abi_type *out) {
  if (l == NULL) {
    *out = jc_abi_scalar(JC_ABI_VOID);
    return;
  }
  if (l->kind == 0) {
    *out = jc_abi_scalar(ffm_abi_scalar_kind(l->carrier));
    return;
  }
  if (l->kind == 4)
    ffm_throw("java/lang/IllegalArgumentException", "Padding layout cannot be passed");
  if (l->size < 0) ffm_throw("java/lang/IllegalArgumentException", "Unbounded layout");
  FfmAbiBuild b;
  memset(&b, 0, sizeof b);
  ffm_abi_flatten(l, 0, &b);
  jc_abi_finish_struct(out, (uint16_t)l->size, (uint16_t)(l->align > 0 ? l->align : 1),
                       b.fields, (uint8_t)b.nfields);
}

static void ffm_raw_to_abi_bytes(const FfmLayout *l, int64_t raw, void *dst) {
  if (l->kind == 0) {
    switch (l->carrier) {
      case 'Z': *(uint8_t *)dst = raw != 0 ? 1 : 0; return;
      case 'B': *(int8_t *)dst = (int8_t)raw; return;
      case 'C': *(uint16_t *)dst = (uint16_t)raw; return;
      case 'S': *(int16_t *)dst = (int16_t)raw; return;
      case 'I': *(int32_t *)dst = (int32_t)raw; return;
      case 'J': *(int64_t *)dst = raw; return;
      case 'F': {
        uint32_t bits = (uint32_t)raw;
        memcpy(dst, &bits, 4);
        return;
      }
      case 'D': {
        uint64_t bits = (uint64_t)raw;
        memcpy(dst, &bits, 8);
        return;
      }
      case 'A': {
        uint64_t p = (uint64_t)ffm_seg_raw_address(raw);
        memcpy(dst, &p, 8);
        return;
      }
    }
  }
  if (l->kind == 2 || l->kind == 3 || l->kind == 1) {
    FfmSegment *s = ffm_seg_of(raw);
    if (s->size < l->size)
      ffm_throw("java/lang/IllegalArgumentException", "Segment too small for layout");
    uint8_t *p = ffm_seg_ptr(s, 0, l->size, 0);
    memcpy(dst, p, (size_t)l->size);
    return;
  }
  memset(dst, 0, (size_t)l->size);
}

static int64_t ffm_abi_bytes_to_raw(const FfmLayout *l, const void *src, int32_t from_return) {
  if (l == NULL) return 0;
  if (l->kind == 0) {
    switch (l->carrier) {
      case 'Z': return *(const uint8_t *)src != 0;
      case 'B': return (int64_t)*(const int8_t *)src;
      case 'C': return (int64_t)*(const uint16_t *)src;
      case 'S': return (int64_t)*(const int16_t *)src;
      case 'I': return (int64_t)*(const int32_t *)src;
      case 'J': return *(const int64_t *)src;
      case 'F': {
        uint32_t bits = 0;
        memcpy(&bits, src, 4);
        return (int64_t)(uint64_t)bits;
      }
      case 'D': {
        uint64_t bits = 0;
        memcpy(&bits, src, 8);
        return (int64_t)bits;
      }
      case 'A': {
        uint64_t p = 0;
        memcpy(&p, src, 8);
        int64_t target_size = 0;
        if (l->has_target && l->target != NULL && l->target->size >= 0)
          target_size = l->target->size;
        return ffm_seg_from_address_len(p, target_size);
      }
    }
  }
  (void)from_return;
  if (l->size < 0) return jc_ffm_null_segment();
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)(l->size > 0 ? l->size : 1));
  if (l->size > 0) memcpy(buf, src, (size_t)l->size);
  return ffm_seg_new_obj(buf, l->size, 0, ffm_global_arena(), 1, 0, 0);
}

/* ------------------------------------------------------------- downcalls */

typedef struct FfmDowncall {
  void *fn;
  int32_t no_symbol;
  int64_t fd_obj;
  FfmFuncDesc *fd;
  FfmLayout *ret;
  FfmLayout **args;
  int32_t nargs;
  int32_t nfixed;
} FfmDowncall;

static int64_t ffm_make_downcall(void *fn, int64_t fd_obj, int32_t nfixed) {
  FfmFuncDesc *fd = (FfmFuncDesc *)ffm_state(fd_obj);
  FfmDowncall *dc = (FfmDowncall *)GC_MALLOC(sizeof(FfmDowncall));
  memset(dc, 0, sizeof *dc);
  dc->fn = fn;
  dc->fd_obj = fd_obj;
  dc->fd = fd;
  dc->ret = fd->ret_obj != 0 ? ffm_layout_of(fd->ret_obj) : NULL;
  dc->nargs = fd->nargs;
  dc->args = (FfmLayout **)GC_MALLOC(sizeof(FfmLayout *) * (size_t)(fd->nargs > 0 ? fd->nargs : 1));
  for (int32_t i = 0; i < fd->nargs; i++) dc->args[i] = ffm_layout_of(fd->arg_objs[i]);
  dc->nfixed = nfixed;
  char *desc = ffm_fd_desc_str(fd);
  return jc_mh_new_foreign_downcall(fn, desc, (int64_t)(intptr_t)dc);
}

int64_t jc_ffm_linker_native(void) {
  static int64_t linker_obj;
  if (linker_obj != 0) return linker_obj;
  linker_obj = ffm_obj("java/lang/foreign/Linker", NULL);
  return linker_obj;
}

int64_t jc_ffm_linker_downcall_symbol(int64_t linker, int64_t seg_obj,
                                      int64_t fd_obj, int64_t opts_arr) {
  (void)linker;
  if (seg_obj == 0 || fd_obj == 0) jc_throw_null();
  FfmSegment *s = ffm_seg_of(seg_obj);
  if (s->arena != NULL) ffm_arena_check(s->arena);
  if (s->is_heap && s->size > 0)
    ffm_throw("java/lang/IllegalArgumentException", "Heap segment not allowed");
  if (s->base == NULL) jc_throw_null();
  return ffm_make_downcall((void *)s->base, fd_obj, ffm_options_nfixed(opts_arr));
}

int64_t jc_ffm_linker_downcall_nosym(int64_t linker, int64_t fd_obj, int64_t opts_arr) {
  (void)linker;
  if (fd_obj == 0) jc_throw_null();
  int32_t nfixed = ffm_options_nfixed(opts_arr);
  /* The no-symbol overload creates a handle whose first argument is the
     function address; adapt a constant-address dispatcher via state. */
  FfmFuncDesc *fd = (FfmFuncDesc *)ffm_state(fd_obj);
  FfmFuncDesc *wrapped = (FfmFuncDesc *)GC_MALLOC(sizeof(FfmFuncDesc));
  memset(wrapped, 0, sizeof *wrapped);
  wrapped->ret_obj = fd->ret_obj;
  wrapped->nargs = fd->nargs + 1;
  wrapped->arg_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)wrapped->nargs);
  wrapped->arg_objs[0] = jc_ffm_layout_const(0); /* ADDRESS */
  for (int32_t i = 0; i < fd->nargs; i++) wrapped->arg_objs[i + 1] = fd->arg_objs[i];
  int64_t wfd_obj = ffm_fd_wrap(wrapped);
  FfmDowncall *dc = (FfmDowncall *)GC_MALLOC(sizeof(FfmDowncall));
  memset(dc, 0, sizeof *dc);
  dc->no_symbol = 1;
  dc->fd = fd;
  dc->ret = fd->ret_obj != 0 ? ffm_layout_of(fd->ret_obj) : NULL;
  dc->nargs = fd->nargs;
  dc->args = (FfmLayout **)GC_MALLOC(sizeof(FfmLayout *) * (size_t)(fd->nargs > 0 ? fd->nargs : 1));
  for (int32_t i = 0; i < fd->nargs; i++) dc->args[i] = ffm_layout_of(fd->arg_objs[i]);
  dc->nfixed = nfixed < 0 ? -1 : nfixed + 1;
  dc->fd_obj = wfd_obj;
  char *desc = ffm_fd_desc_str(wrapped);
  return jc_mh_new_foreign_downcall(NULL, desc, (int64_t)(intptr_t)dc);
}

int64_t jc_ffm_downcall_call(int64_t state_ptr, const int64_t *args, int32_t nargs) {
  FfmDowncall *dc = (FfmDowncall *)(intptr_t)state_ptr;
  if (dc == NULL) jc_throw_null();
  void *fn = dc->fn;
  if (dc->no_symbol) {
    /* no-symbol overload: first Java argument is the function address */
    if (nargs < 1) ffm_throw("java/lang/IllegalArgumentException", "Missing function address");
    FfmSegment *target = ffm_seg_of(args[0]);
    if (target->arena != NULL) ffm_arena_check(target->arena);
    if (target->is_heap && target->size > 0)
      ffm_throw("java/lang/IllegalArgumentException", "Heap segment not allowed");
    fn = (void *)target->base;
    args++;
    nargs--;
  }
  if (fn == NULL) jc_throw_null();
  if (nargs != dc->nargs)
    ffm_throw("java/lang/IllegalArgumentException", "Wrong number of arguments");

  jc_abi_type ret_type;
  ffm_layout_to_abi(dc->ret, &ret_type);
  jc_abi_type arg_types[FFM_MAX_ARGS];
  uint64_t storage[FFM_MAX_ARGS][4];
  jc_abi_value vals[FFM_MAX_ARGS];
  memset(storage, 0, sizeof storage);
  memset(vals, 0, sizeof vals);
  for (int32_t i = 0; i < nargs; i++) {
    FfmLayout *l = dc->args[i];
    ffm_layout_to_abi(l, &arg_types[i]);
    size_t sz = l->size > 0 ? (size_t)l->size : 8;
    uint8_t *buf = (uint8_t *)storage[i];
    if (arg_types[i].kind == JC_ABI_STRUCT) {
      if (sz > sizeof(storage[i])) {
        buf = (uint8_t *)calloc(1, sz);
      }
      ffm_raw_to_abi_bytes(l, args[i], buf);
      vals[i].data = buf;
      vals[i].size = sz;
    } else {
      ffm_raw_to_abi_bytes(l, args[i], buf);
      vals[i].data = buf;
      vals[i].size = arg_types[i].size > 0 ? arg_types[i].size : 8;
    }
  }
  int64_t rsz = dc->ret != NULL && dc->ret->kind != 4 ? dc->ret->size : 0;
  if (rsz < 0) rsz = 0;
  uint8_t *retbuf = (uint8_t *)calloc(1, rsz > 64 ? (size_t)rsz : 64);
  int rc = jc_abi_call(fn, &ret_type, arg_types, nargs, dc->nfixed, vals, retbuf);
  for (int32_t i = 0; i < nargs; i++) {
    if (vals[i].data != NULL && vals[i].data != (uint8_t *)storage[i]) free((void *)vals[i].data);
  }
  if (rc != 0) {
    free(retbuf);
    ffm_throw("java/lang/UnsupportedOperationException",
              "native call ABI is not supported on this target");
    return 0;
  }
  int64_t out = 0;
  if (dc->ret != NULL) out = ffm_abi_bytes_to_raw(dc->ret, retbuf, 1);
  free(retbuf);
  return out;
}

/* -------------------------------------------------------------- lookups */

typedef struct FfmLookup {
  int32_t kind; /* 0 process/loader/default, 1 library handle, 2 chain */
  void *handle;
  int64_t arena_obj;
  FfmArena *arena;
  struct FfmLookup *a;
  struct FfmLookup *b;
} FfmLookup;

static int64_t ffm_lookup_wrap(FfmLookup *lk) {
  return ffm_obj("java/lang/foreign/SymbolLookup", lk);
}

static FfmLookup *ffm_lookup_new(int32_t kind) {
  FfmLookup *lk = (FfmLookup *)GC_MALLOC(sizeof(FfmLookup));
  memset(lk, 0, sizeof *lk);
  lk->kind = kind;
  return lk;
}

int64_t jc_ffm_lookup_loader(void) {
  return ffm_lookup_wrap(ffm_lookup_new(0));
}

int64_t jc_ffm_lookup_library_str(int64_t name_obj, int64_t arena_obj) {
  if (name_obj == 0 || arena_obj == 0) jc_throw_null();
  FfmArena *ar = ffm_arena_of(arena_obj);
  ffm_arena_check(ar);
  char *name = ffm_utf8(name_obj);
  void *h = jc_dl_open(name);
  if (h == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "Library not found: %s", name);
    ffm_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  ffm_arena_track(ar, h, 0, 2);
  FfmLookup *lk = ffm_lookup_new(1);
  lk->handle = h;
  lk->arena_obj = arena_obj;
  lk->arena = ar;
  return ffm_lookup_wrap(lk);
}

int64_t jc_ffm_lookup_library_path(int64_t path_obj, int64_t arena_obj) {
  if (path_obj == 0 || arena_obj == 0) jc_throw_null();
  int64_t str_obj = jc_path_toString(path_obj);
  return jc_ffm_lookup_library_str(str_obj, arena_obj);
}

int64_t jc_ffm_lookup_or(int64_t obj, int64_t other) {
  if (obj == 0 || other == 0) jc_throw_null();
  FfmLookup *lk = ffm_lookup_new(2);
  lk->a = (FfmLookup *)ffm_state(obj);
  lk->b = (FfmLookup *)ffm_state(other);
  return ffm_lookup_wrap(lk);
}

static void *ffm_lookup_find_ptr(FfmLookup *lk, const char *name) {
  if (lk == NULL || name == NULL) return NULL;
  if (lk->kind == 1) {
    if (lk->arena != NULL) ffm_arena_check(lk->arena);
    return jc_dl_symbol(lk->handle, name);
  }
  if (lk->kind == 2) {
    void *p = ffm_lookup_find_ptr(lk->a, name);
    return p != NULL ? p : ffm_lookup_find_ptr(lk->b, name);
  }
  void *p = jc_jni_lookup_symbol(name);
  if (p != NULL) return p;
  void *proc = jc_dl_open(NULL);
  if (proc != NULL) {
    p = jc_dl_symbol(proc, name);
    jc_dl_close(proc);
  }
  return p;
}

int64_t jc_ffm_lookup_find(int64_t obj, int64_t name_obj) {
  if (obj == 0 || name_obj == 0) jc_throw_null();
  FfmLookup *lk = (FfmLookup *)ffm_state(obj);
  char *name = ffm_utf8(name_obj);
  void *p = ffm_lookup_find_ptr(lk, name);
  if (p == NULL) return jc_optional_empty();
  return jc_optional_of(ffm_seg_from_address_len((uint64_t)(uintptr_t)p, 0));
}

int64_t jc_ffm_linker_default_lookup(int64_t linker) {
  (void)linker;
  return jc_ffm_lookup_loader();
}

/* -------------------------------------------------------- arenas/allocator */

int64_t jc_ffm_arena_auto(void) {
  FfmArena *a = ffm_arena_new(0);
  return ffm_arena_wrap(a);
}

int64_t jc_ffm_arena_global(void) {
  ffm_global_arena();
  return g_global_arena_obj;
}

int64_t jc_ffm_arena_confined(void) {
  return ffm_arena_wrap(ffm_arena_new(2));
}

int64_t jc_ffm_arena_shared(void) {
  return ffm_arena_wrap(ffm_arena_new(3));
}

int64_t jc_ffm_arena_scope(int64_t obj) { return ffm_arena_scope(obj); }

static void ffm_frees_release(FfmFree *list) {
  while (list != NULL) {
    FfmFree *next = list->next;
    if (list->kind == 0) free(list->ptr);
    else if (list->kind == 2) jc_dl_close(list->ptr);
#ifdef _WIN32
    else if (list->kind == 1) VirtualFree(list->ptr, 0, MEM_RELEASE);
#else
    else if (list->kind == 1) munmap(list->ptr, list->map_size);
#endif
    free(list);
    list = next;
  }
}

void jc_ffm_arena_close(int64_t obj) {
  FfmArena *a = ffm_arena_of(obj);
  if (a->kind == 0 || a->kind == 1)
    ffm_throw("java/lang/UnsupportedOperationException",
              "Attempted to close a non-closeable session");
  pthread_mutex_lock(&a->lock);
  if (!a->alive) {
    pthread_mutex_unlock(&a->lock);
    ffm_throw("java/lang/IllegalStateException", "Already closed");
    return;
  }
  a->alive = 0;
  FfmFree *list = a->frees;
  a->frees = NULL;
  FfmUpcall *ups = a->upcalls;
  a->upcalls = NULL;
  pthread_mutex_unlock(&a->lock);
  ffm_frees_release(list);
  ffm_upcalls_release(ups);
}

static FfmAllocator *ffm_allocator_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  FfmAllocator *al = (FfmAllocator *)ffm_state(obj);
  if (al == NULL) jc_throw_null();
  return al;
}

static int64_t ffm_allocator_wrap(FfmAllocator *al) {
  return ffm_obj("java/lang/foreign/SegmentAllocator", al);
}

static int64_t ffm_allocator_new(int32_t kind, int64_t seg_obj) {
  FfmAllocator *al = (FfmAllocator *)GC_MALLOC(sizeof(FfmAllocator));
  memset(al, 0, sizeof *al);
  al->kind = kind;
  al->seg_obj = seg_obj;
  return ffm_allocator_wrap(al);
}

int64_t jc_ffm_allocator_slicing(int64_t seg_obj) {
  if (seg_obj == 0) jc_throw_null();
  FfmSegment *s = ffm_seg_of(seg_obj);
  (void)s;
  return ffm_allocator_new(0, seg_obj);
}

int64_t jc_ffm_allocator_prefix(int64_t seg_obj) {
  if (seg_obj == 0) jc_throw_null();
  return ffm_allocator_new(1, seg_obj);
}

static int64_t ffm_arena_allocate_seg(FfmArena *a, int64_t size, int64_t align, int32_t *err) {
  void *p = ffm_arena_alloc_bytes(a, size, align, err);
  if (*err) return 0;
  return ffm_seg_new_obj((uint8_t *)p, size, 0, a, 1, 0, 0);
}

int64_t jc_ffm_allocate(int64_t alloc_obj, int64_t size, int64_t align) {
  if (alloc_obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(alloc_obj);
  if (k != NULL && k->name != NULL && strcmp(k->name, "java/lang/foreign/Arena") == 0) {
    int32_t err = 0;
    int64_t seg = ffm_arena_allocate_seg(ffm_arena_of(alloc_obj), size, align, &err);
    return seg;
  }
  FfmAllocator *al = ffm_allocator_of(alloc_obj);
  FfmSegment *backing = ffm_seg_of(al->seg_obj);
  if (al->kind == 0) {
    int64_t off = ffm_align_up(al->cursor, align > 0 ? align : 1);
    if (off < 0 || size < 0 || off + size > backing->size)
      ffm_throw("java/lang/IndexOutOfBoundsException", "Slicing allocator out of bounds");
    al->cursor = off + size;
    uint8_t *base = ffm_seg_ptr(backing, off, size, 0);
    return ffm_seg_new_obj(base, size, backing->heap_obj, backing->arena,
                           backing->is_native, backing->is_heap, backing->readonly);
  }
  /* prefix allocator: keep previously allocated prefixes and return a slice
     starting at the current offset (same strategy as slicing). */
  int64_t off = al->cursor;
  if (off < 0 || size < 0 || off + size > backing->size)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Prefix allocator out of bounds");
  al->cursor = off + size;
  uint8_t *base = ffm_seg_ptr(backing, off, size, 0);
  return ffm_seg_new_obj(base, size, backing->heap_obj, backing->arena,
                         backing->is_native, backing->is_heap, backing->readonly);
}

int64_t jc_ffm_allocate_default(int64_t alloc_obj, int64_t size) {
  return jc_ffm_allocate(alloc_obj, size, 1);
}

int64_t jc_ffm_allocate_layout(int64_t alloc_obj, int64_t layout_obj) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  return jc_ffm_allocate(alloc_obj, l->size, l->align);
}

int64_t jc_ffm_allocate_array_layout(int64_t alloc_obj, int64_t layout_obj, int64_t count) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  if (count < 0) ffm_throw("java/lang/IllegalArgumentException", "Negative array count");
  return jc_ffm_allocate(alloc_obj, l->size * count, l->align);
}

int64_t jc_ffm_allocate_utf8(int64_t alloc_obj, int64_t str_obj) {
  if (str_obj == 0) jc_throw_null();
  char *s = ffm_utf8(str_obj);
  int64_t len = (int64_t)strlen(s);
  int64_t seg = jc_ffm_allocate(alloc_obj, len + 1, 1);
  FfmSegment *sg = ffm_seg_of(seg);
  memcpy(ffm_seg_ptr(sg, 0, len + 1, 1), s, (size_t)(len + 1));
  return seg;
}

int64_t jc_ffm_allocate_val(int64_t alloc_obj, int64_t layout_obj, int64_t raw) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  int64_t seg = jc_ffm_allocate(alloc_obj, l->size, l->align);
  FfmSegment *sg = ffm_seg_of(seg);
  ffm_layout_store(l, ffm_seg_ptr(sg, 0, l->size, 0), (uint64_t)raw);
  return seg;
}

int64_t jc_ffm_allocate_addr(int64_t alloc_obj, int64_t layout_obj, int64_t seg_obj) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  int64_t seg = jc_ffm_allocate(alloc_obj, l->size, l->align);
  FfmSegment *sg = ffm_seg_of(seg);
  uint64_t p = (uint64_t)ffm_seg_raw_address(seg_obj);
  ffm_layout_store(l, ffm_seg_ptr(sg, 0, l->size, 0), p);
  return seg;
}

int64_t jc_ffm_allocate_arr(int64_t alloc_obj, int64_t layout_obj, int64_t arr_obj) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  jc_array *a = ffm_arr(arr_obj);
  int64_t seg = jc_ffm_allocate(alloc_obj, l->size * a->length, l->align);
  FfmSegment *sg = ffm_seg_of(seg);
  uint8_t *dst = ffm_seg_ptr(sg, 0, l->size * a->length, 1);
  for (int32_t i = 0; i < a->length; i++) {
    uint64_t raw = 0;
    switch (l->carrier) {
      case 'Z': raw = ((uint8_t *)a->data)[i] != 0; break;
      case 'B': raw = (uint64_t)((int8_t *)a->data)[i]; break;
      case 'C': raw = ((uint16_t *)a->data)[i]; break;
      case 'S': raw = (uint64_t)((int16_t *)a->data)[i]; break;
      case 'I': raw = (uint64_t)(int64_t)((int32_t *)a->data)[i]; break;
      case 'J': raw = (uint64_t)((int64_t *)a->data)[i]; break;
      case 'F': {
        uint32_t bits = 0;
        memcpy(&bits, (char *)a->data + (size_t)i * 4, 4);
        raw = bits;
        break;
      }
      case 'D': {
        uint64_t bits = 0;
        memcpy(&bits, (char *)a->data + (size_t)i * 8, 8);
        raw = bits;
        break;
      }
      default: raw = 0; break;
    }
    ffm_layout_store(l, dst + (size_t)i * (size_t)l->size, raw);
  }
  return seg;
}

/* ------------------------------------------------------- segment accessors */

int64_t jc_ffm_seg_address(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->arena != NULL) ffm_arena_check(s->arena);
  if (s->is_heap) return 0;
  return (int64_t)(uintptr_t)s->base;
}

int64_t jc_ffm_seg_size(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->arena != NULL) ffm_arena_check(s->arena);
  return s->size;
}

int64_t jc_ffm_seg_scope(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->arena == NULL) return ffm_arena_scope(jc_ffm_arena_global());
  if (s->arena->scope_obj == 0)
    s->arena->scope_obj = ffm_obj("java/lang/foreign/MemorySegment$Scope", s->arena);
  return s->arena->scope_obj;
}

int64_t jc_ffm_seg_heapbase(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->heap_obj == 0) return jc_optional_empty();
  return jc_optional_of(s->heap_obj);
}

int32_t jc_ffm_seg_accessible(int64_t obj, int64_t thread_obj) {
  (void)thread_obj;
  FfmSegment *s = ffm_seg_of(obj);
  if (!ffm_scope_alive_of(s)) return 0;
  if (s->arena != NULL && s->arena->kind == 2)
    return pthread_equal(s->arena->owner, pthread_self()) ? 1 : 0;
  return 1;
}

int64_t jc_ffm_seg_slice_from(int64_t obj, int64_t off) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->arena != NULL) ffm_arena_check(s->arena);
  if (off < 0 || off > s->size)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Slice offset out of bounds");
  return ffm_seg_new_obj(s->base != NULL ? s->base + off : NULL, s->size - off,
                         s->heap_obj, s->arena, s->is_native, s->is_heap, s->readonly);
}

int64_t jc_ffm_seg_slice(int64_t obj, int64_t off, int64_t size) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->arena != NULL) ffm_arena_check(s->arena);
  if (off < 0 || size < 0 || off > s->size || size > s->size - off)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Slice out of bounds");
  return ffm_seg_new_obj(s->base != NULL ? s->base + off : NULL, size,
                         s->heap_obj, s->arena, s->is_native, s->is_heap, s->readonly);
}

int64_t jc_ffm_seg_slice_align(int64_t obj, int64_t off, int64_t size, int64_t align) {
  if (align <= 0 || !ffm_pow2(align))
    ffm_throw("java/lang/IllegalArgumentException", "Invalid alignment");
  return jc_ffm_seg_slice(obj, off, size);
}

int64_t jc_ffm_seg_slice_layout(int64_t obj, int64_t off, int64_t layout_obj) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  return jc_ffm_seg_slice(obj, off, l->size);
}

int64_t jc_ffm_seg_reinterpret(int64_t obj, int64_t newsize) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->is_heap) ffm_throw("java/lang/UnsupportedOperationException", "Cannot reinterpret heap segment");
  if (newsize < 0) ffm_throw("java/lang/IllegalArgumentException", "Negative segment size");
  return ffm_seg_new_obj(s->base, newsize, 0, s->arena, 1, 0, s->readonly);
}

int64_t jc_ffm_seg_reinterpret_arena(int64_t obj, int64_t arena_obj, int64_t consumer) {
  (void)consumer;
  FfmSegment *s = ffm_seg_of(obj);
  FfmArena *a = ffm_arena_of(arena_obj);
  ffm_arena_check(a);
  if (s->is_heap) ffm_throw("java/lang/UnsupportedOperationException", "Cannot reinterpret heap segment");
  return ffm_seg_new_obj(s->base, s->size, 0, a, 1, 0, s->readonly);
}

int64_t jc_ffm_seg_reinterpret_arena_size(int64_t obj, int64_t newsize,
                                          int64_t arena_obj, int64_t consumer) {
  (void)consumer;
  FfmSegment *s = ffm_seg_of(obj);
  FfmArena *a = ffm_arena_of(arena_obj);
  ffm_arena_check(a);
  if (s->is_heap) ffm_throw("java/lang/UnsupportedOperationException", "Cannot reinterpret heap segment");
  if (newsize < 0) ffm_throw("java/lang/IllegalArgumentException", "Negative segment size");
  return ffm_seg_new_obj(s->base, newsize, 0, a, 1, 0, s->readonly);
}

int32_t jc_ffm_seg_readonly(int64_t obj) { return ffm_seg_of(obj)->readonly ? 1 : 0; }
int32_t jc_ffm_seg_native(int64_t obj) { return ffm_seg_of(obj)->is_native ? 1 : 0; }
int32_t jc_ffm_seg_mapped(int64_t obj) { (void)obj; return 0; }
int32_t jc_ffm_true(void) { return 1; }
void jc_ffm_noop(void) {}

int64_t jc_ffm_seg_as_readonly(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  FfmSegment *n = (FfmSegment *)GC_MALLOC(sizeof(FfmSegment));
  *n = *s;
  n->readonly = 1;
  return ffm_seg_wrap(n);
}

int64_t jc_ffm_seg_overlap(int64_t obj, int64_t other_obj) {
  FfmSegment *a = ffm_seg_of(obj);
  FfmSegment *b = ffm_seg_of(other_obj);
  if (a->base == NULL || b->base == NULL) return jc_optional_empty();
  uintptr_t a0 = (uintptr_t)a->base, a1 = a0 + (uintptr_t)a->size;
  uintptr_t b0 = (uintptr_t)b->base, b1 = b0 + (uintptr_t)b->size;
  uintptr_t lo = a0 > b0 ? a0 : b0;
  uintptr_t hi = a1 < b1 ? a1 : b1;
  if (lo >= hi) return jc_optional_empty();
  int64_t seg = ffm_seg_new_obj((uint8_t *)lo, (int64_t)(hi - lo), 0, a->arena, a->is_native, 0, a->readonly);
  return jc_optional_of(seg);
}

int64_t jc_ffm_seg_offset(int64_t obj, int64_t other_obj) {
  FfmSegment *a = ffm_seg_of(obj);
  FfmSegment *b = ffm_seg_of(other_obj);
  if (a->arena != b->arena)
    ffm_throw("java/lang/IllegalArgumentException", "Segments have different scopes");
  return (int64_t)((uintptr_t)b->base - (uintptr_t)a->base);
}

int64_t jc_ffm_seg_fill(int64_t obj, int64_t val) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->size > 0) memset(ffm_seg_ptr(s, 0, s->size, 1), (int)(val & 0xff), (size_t)s->size);
  return obj;
}

int64_t jc_ffm_seg_copy_from(int64_t obj, int64_t src_obj) {
  FfmSegment *dst = ffm_seg_of(obj);
  FfmSegment *src = ffm_seg_of(src_obj);
  if (src->size > dst->size)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Source segment too large");
  if (src->size > 0) {
    uint8_t *sp = ffm_seg_ptr(src, 0, src->size, 0);
    uint8_t *dp = ffm_seg_ptr(dst, 0, src->size, 1);
    memmove(dp, sp, (size_t)src->size);
  }
  return obj;
}

static int64_t ffm_seg_mismatch_range_impl(int64_t a_obj, int64_t ao, int64_t alen,
                                           int64_t b_obj, int64_t bo, int64_t blen) {
  FfmSegment *a = ffm_seg_of(a_obj);
  FfmSegment *b = ffm_seg_of(b_obj);
  if (ao < 0 || bo < 0 || alen < 0 || blen < 0 ||
      ao > a->size || alen > a->size - ao || bo > b->size || blen > b->size - bo)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Mismatch range out of bounds");
  uint8_t *ap = alen > 0 ? ffm_seg_ptr(a, ao, alen, 0) : NULL;
  uint8_t *bp = blen > 0 ? ffm_seg_ptr(b, bo, blen, 0) : NULL;
  int64_t n = alen < blen ? alen : blen;
  for (int64_t i = 0; i < n; i++) if (ap[i] != bp[i]) return i;
  if (alen != blen) return n;
  return -1;
}

int64_t jc_ffm_seg_mismatch(int64_t obj, int64_t other_obj) {
  FfmSegment *a = ffm_seg_of(obj);
  FfmSegment *b = ffm_seg_of(other_obj);
  return ffm_seg_mismatch_range_impl(obj, 0, a->size, other_obj, 0, b->size);
}

int64_t jc_ffm_seg_mismatch_static(int64_t a, int64_t b) {
  return jc_ffm_seg_mismatch(a, b);
}

int64_t jc_ffm_seg_mismatch_range(int64_t a, int64_t ao, int64_t alen,
                                  int64_t b, int64_t bo, int64_t blen) {
  return ffm_seg_mismatch_range_impl(a, ao, alen, b, bo, blen);
}

int64_t jc_ffm_seg_as_bytebuffer(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  if (s->base == NULL) return jc_bb_new_direct(NULL, 0);
  return jc_bb_new_direct(s->base, s->size);
}

int64_t jc_ffm_seg_get_utf8(int64_t obj, int64_t off) {
  FfmSegment *s = ffm_seg_of(obj);
  ffm_seg_check(s, off, 1, 0);
  uint8_t *p = ffm_seg_ptr(s, off, 1, 0);
  int64_t avail = s->size - off;
  int64_t n = 0;
  while (n < avail && p[n] != 0) n++;
  if (n == avail) ffm_throw("java/lang/IndexOutOfBoundsException", "Missing string terminator");
  return jc_string_from_utf8((const char *)p, (int32_t)n);
}

void jc_ffm_seg_set_utf8(int64_t obj, int64_t off, int64_t str_obj) {
  if (str_obj == 0) jc_throw_null();
  FfmSegment *s = ffm_seg_of(obj);
  char *u = ffm_utf8(str_obj);
  int64_t len = (int64_t)strlen(u);
  uint8_t *p = ffm_seg_ptr(s, off, len + 1, 1);
  memcpy(p, u, (size_t)(len + 1));
}

int64_t jc_ffm_seg_to_array(int64_t obj, int64_t layout_obj) {
  FfmSegment *s = ffm_seg_of(obj);
  FfmLayout *l = ffm_layout_of(layout_obj);
  if (l->kind != 0) ffm_throw("java/lang/IllegalArgumentException", "Not a value layout");
  if (l->size <= 0 || s->size % l->size != 0)
    ffm_throw("java/lang/IllegalArgumentException", "Segment size not a multiple of layout size");
  int64_t n = s->size / l->size;
  if (n > 0x7fffffff) ffm_throw("java/lang/OutOfMemoryError", "Array too large");
  const char *acls = "[B";
  int32_t esz = 1;
  switch (l->carrier) {
    case 'Z': acls = "[Z"; esz = 1; break;
    case 'B': acls = "[B"; esz = 1; break;
    case 'C': acls = "[C"; esz = 2; break;
    case 'S': acls = "[S"; esz = 2; break;
    case 'I': acls = "[I"; esz = 4; break;
    case 'J': acls = "[J"; esz = 8; break;
    case 'F': acls = "[F"; esz = 4; break;
    case 'D': acls = "[D"; esz = 8; break;
    default: ffm_throw("java/lang/UnsupportedOperationException", "Unsupported layout for toArray"); break;
  }
  int64_t arr = ffm_make_array(acls, (int32_t)n, esz);
  jc_array *a = ffm_arr(arr);
  uint8_t *p = n > 0 ? ffm_seg_ptr(s, 0, s->size, 0) : NULL;
  for (int64_t i = 0; i < n; i++) {
    uint64_t v = ffm_layout_load(l, p + i * (size_t)l->size);
    uint8_t *d = (uint8_t *)a->data + i * (size_t)esz;
    switch (l->carrier) {
      case 'F': { uint32_t bits = (uint32_t)v; memcpy(d, &bits, 4); break; }
      case 'D': { uint64_t bits = v; memcpy(d, &bits, 8); break; }
      default: memcpy(d, &v, (size_t)esz); break;
    }
  }
  return arr;
}

static int64_t ffm_array_elem_size(jc_class *ak) {
  if (ak == NULL || ak->component == NULL) return 0;
  const char *cn = ak->component->name;
  if (cn == NULL) return 0;
  if (strcmp(cn, "boolean") == 0 || strcmp(cn, "byte") == 0) return 1;
  if (strcmp(cn, "char") == 0 || strcmp(cn, "short") == 0) return 2;
  if (strcmp(cn, "int") == 0 || strcmp(cn, "float") == 0) return 4;
  if (strcmp(cn, "long") == 0 || strcmp(cn, "double") == 0) return 8;
  return 0;
}

int64_t jc_ffm_seg_of_array(int64_t arr_obj) {
  if (arr_obj == 0) jc_throw_null();
  jc_array *a = ffm_arr(arr_obj);
  int64_t esz = ffm_array_elem_size(a->klass);
  if (esz <= 0) esz = a->elem_size > 0 ? a->elem_size : 8;
  return ffm_seg_new_obj((uint8_t *)a->data, (int64_t)a->length * esz,
                         arr_obj, ffm_global_arena(), 0, 1, 0);
}

int64_t jc_ffm_seg_of_address(int64_t addr) {
  return ffm_seg_from_address_len((uint64_t)addr, 0);
}

int64_t jc_ffm_seg_of_buffer(int64_t buf_obj) {
  if (buf_obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(buf_obj);
  if (k == NULL || !ffm_is_subclass(k, "java/nio/ByteBuffer"))
    ffm_throw("java/lang/IllegalArgumentException", "Unsupported buffer");
  void *p = jc_bb_data(buf_obj);
  int64_t cap = jc_bb_capacity(buf_obj);
  return ffm_seg_new_obj((uint8_t *)p, cap, 0, ffm_global_arena(), 1, 0, 0);
}

void jc_ffm_seg_copy(int64_t src_obj, int64_t src_off, int64_t dst_obj,
                     int64_t dst_off, int64_t bytes) {
  FfmSegment *src = ffm_seg_of(src_obj);
  FfmSegment *dst = ffm_seg_of(dst_obj);
  if (bytes < 0) ffm_throw("java/lang/IllegalArgumentException", "Negative copy length");
  uint8_t *sp = bytes > 0 ? ffm_seg_ptr(src, src_off, bytes, 0) : NULL;
  uint8_t *dp = bytes > 0 ? ffm_seg_ptr(dst, dst_off, bytes, 1) : NULL;
  if (bytes > 0) memmove(dp, sp, (size_t)bytes);
}

void jc_ffm_seg_copy_layout(int64_t src_obj, int64_t src_layout, int64_t src_off,
                            int64_t dst_obj, int64_t dst_layout, int64_t dst_off,
                            int64_t count) {
  FfmLayout *sl = ffm_layout_of(src_layout);
  FfmLayout *dl = ffm_layout_of(dst_layout);
  if (sl->size != dl->size)
    ffm_throw("java/lang/IllegalArgumentException", "Layout sizes differ");
  if (count < 0 || (sl->size > 0 && count > INT64_MAX / sl->size))
    ffm_throw("java/lang/IllegalArgumentException", "Invalid copy count");
  jc_ffm_seg_copy(src_obj, src_off, dst_obj, dst_off, count * sl->size);
}

static void ffm_array_to_seg(int64_t arr_obj, int32_t idx, int64_t seg_obj,
                             FfmLayout *l, int64_t off, int32_t count) {
  jc_array *a = ffm_arr(arr_obj);
  FfmSegment *s = ffm_seg_of(seg_obj);
  if (idx < 0 || count < 0 || idx > a->length || count > a->length - idx)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Array range out of bounds");
  if (l->kind != 0) ffm_throw("java/lang/IllegalArgumentException", "Not a value layout");
  if (count > 0) ffm_seg_check(s, off, (int64_t)count * l->size, 1);
  uint8_t *d = count > 0 ? ffm_seg_ptr(s, off, (int64_t)count * l->size, 1) : NULL;
  for (int32_t i = 0; i < count; i++) {
    uint64_t raw = 0;
    switch (l->carrier) {
      case 'Z': raw = ((uint8_t *)a->data)[idx + i] != 0; break;
      case 'B': raw = (uint64_t)((int8_t *)a->data)[idx + i]; break;
      case 'C': raw = ((uint16_t *)a->data)[idx + i]; break;
      case 'S': raw = (uint64_t)((int16_t *)a->data)[idx + i]; break;
      case 'I': raw = (uint64_t)(int64_t)((int32_t *)a->data)[idx + i]; break;
      case 'J': raw = (uint64_t)((int64_t *)a->data)[idx + i]; break;
      case 'F': { uint32_t bits = 0; memcpy(&bits, (char *)a->data + (size_t)(idx + i) * 4, 4); raw = bits; break; }
      case 'D': { uint64_t bits = 0; memcpy(&bits, (char *)a->data + (size_t)(idx + i) * 8, 8); raw = bits; break; }
      default: ffm_throw("java/lang/UnsupportedOperationException", "Unsupported layout"); break;
    }
    ffm_layout_store(l, d + (size_t)i * (size_t)l->size, raw);
  }
}

void jc_ffm_seg_copy_from_array(int64_t arr_obj, int32_t idx, int64_t seg_obj,
                                int64_t layout_obj, int64_t off, int32_t count) {
  ffm_array_to_seg(arr_obj, idx, seg_obj, ffm_layout_of(layout_obj), off, count);
}

void jc_ffm_seg_copy_to_array(int64_t seg_obj, int64_t layout_obj, int64_t off,
                              int64_t arr_obj, int32_t idx, int32_t count) {
  FfmLayout *l = ffm_layout_of(layout_obj);
  FfmSegment *s = ffm_seg_of(seg_obj);
  jc_array *a = ffm_arr(arr_obj);
  if (idx < 0 || count < 0 || idx > a->length || count > a->length - idx)
    ffm_throw("java/lang/IndexOutOfBoundsException", "Array range out of bounds");
  if (l->kind != 0) ffm_throw("java/lang/IllegalArgumentException", "Not a value layout");
  if (count > 0) ffm_seg_check(s, off, (int64_t)count * l->size, 0);
  uint8_t *p = count > 0 ? ffm_seg_ptr(s, off, (int64_t)count * l->size, 0) : NULL;
  for (int32_t i = 0; i < count; i++) {
    uint64_t raw = ffm_layout_load(l, p + (size_t)i * (size_t)l->size);
    uint8_t *d = (uint8_t *)a->data;
    switch (l->carrier) {
      case 'Z': ((uint8_t *)d)[idx + i] = raw != 0; break;
      case 'B': ((int8_t *)d)[idx + i] = (int8_t)raw; break;
      case 'C': ((uint16_t *)d)[idx + i] = (uint16_t)raw; break;
      case 'S': ((int16_t *)d)[idx + i] = (int16_t)raw; break;
      case 'I': ((int32_t *)d)[idx + i] = (int32_t)raw; break;
      case 'J': ((int64_t *)d)[idx + i] = (int64_t)raw; break;
      case 'F': { uint32_t bits = (uint32_t)raw; memcpy(d + (size_t)(idx + i) * 4, &bits, 4); break; }
      case 'D': { uint64_t bits = raw; memcpy(d + (size_t)(idx + i) * 8, &bits, 8); break; }
      default: ffm_throw("java/lang/UnsupportedOperationException", "Unsupported layout"); break;
    }
  }
}

/* ----------------------------------------------------- get/set helpers */

static int64_t ffm_seg_get_layout(int64_t seg_obj, int64_t layout_obj, int64_t index,
                                  int32_t at_index) {
  FfmSegment *s = ffm_seg_of(seg_obj);
  FfmLayout *l = ffm_layout_of(layout_obj);
  if (l->kind != 0) ffm_throw("java/lang/IllegalArgumentException", "Not a value layout");
  int64_t off = at_index ? index * l->size : index;
  if (at_index && (index < 0)) ffm_throw("java/lang/IndexOutOfBoundsException", "Negative index");
  uint8_t *p = ffm_seg_ptr(s, off, l->size, 0);
  uint64_t raw = ffm_layout_load(l, p);
  if (l->carrier == 'A') {
    return ffm_seg_from_address_len(raw, l->has_target && l->target ? l->target->size : 0);
  }
  if (l->carrier == 'Z') return raw != 0;
  if (l->carrier == 'B') return (int64_t)(int8_t)raw;
  if (l->carrier == 'S') return (int64_t)(int16_t)raw;
  if (l->carrier == 'I') return (int64_t)(int32_t)raw;
  if (l->carrier == 'C') return (int64_t)(uint16_t)raw;
  return (int64_t)raw;
}

static void ffm_seg_set_layout(int64_t seg_obj, int64_t layout_obj, int64_t index,
                               int64_t raw, int32_t at_index) {
  FfmSegment *s = ffm_seg_of(seg_obj);
  FfmLayout *l = ffm_layout_of(layout_obj);
  if (l->kind != 0) ffm_throw("java/lang/IllegalArgumentException", "Not a value layout");
  int64_t off = at_index ? index * l->size : index;
  if (at_index && index < 0) ffm_throw("java/lang/IndexOutOfBoundsException", "Negative index");
  if (l->carrier == 'A') raw = ffm_seg_raw_address(raw);
  uint8_t *p = ffm_seg_ptr(s, off, l->size, 1);
  ffm_layout_store(l, p, (uint64_t)raw);
}

#define FFM_GET_SET(NAME, CARRIER) \
  int64_t jc_ffm_seg_get_##NAME(int64_t s, int64_t l, int64_t o) { \
    (void)CARRIER; return ffm_seg_get_layout(s, l, o, 0); \
  } \
  void jc_ffm_seg_set_##NAME(int64_t s, int64_t l, int64_t o, int64_t v) { \
    (void)CARRIER; ffm_seg_set_layout(s, l, o, v, 0); \
  } \
  int64_t jc_ffm_seg_get_at_##NAME(int64_t s, int64_t l, int64_t i) { \
    (void)CARRIER; return ffm_seg_get_layout(s, l, i, 1); \
  } \
  void jc_ffm_seg_set_at_##NAME(int64_t s, int64_t l, int64_t i, int64_t v) { \
    (void)CARRIER; ffm_seg_set_layout(s, l, i, v, 1); \
  }

FFM_GET_SET(OfByte, 'B')
FFM_GET_SET(OfBoolean, 'Z')
FFM_GET_SET(OfChar, 'C')
FFM_GET_SET(OfShort, 'S')
FFM_GET_SET(OfInt, 'I')
FFM_GET_SET(OfLong, 'J')
FFM_GET_SET(OfFloat, 'F')
FFM_GET_SET(OfDouble, 'D')

int64_t jc_ffm_seg_get_address(int64_t s, int64_t l, int64_t o) { return ffm_seg_get_layout(s, l, o, 0); }
void jc_ffm_seg_set_address(int64_t s, int64_t l, int64_t o, int64_t v) { ffm_seg_set_layout(s, l, o, v, 0); }
int64_t jc_ffm_seg_get_at_address(int64_t s, int64_t l, int64_t i) { return ffm_seg_get_layout(s, l, i, 1); }
void jc_ffm_seg_set_at_address(int64_t s, int64_t l, int64_t i, int64_t v) { ffm_seg_set_layout(s, l, i, v, 1); }

int32_t jc_ffm_seg_equals(int64_t obj, int64_t other) {
  if (obj == other) return 1;
  if (other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || ok->name == NULL || strcmp(ok->name, "java/lang/foreign/MemorySegment") != 0)
    return 0;
  FfmSegment *a = ffm_seg_of(obj);
  FfmSegment *b = ffm_seg_of(other);
  return a->base == b->base && a->size == b->size && a->arena == b->arena;
}

int32_t jc_ffm_seg_hash(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  uintptr_t p = (uintptr_t)s->base;
  int32_t h = (int32_t)(p ^ (p >> 32)) * 31 + (int32_t)s->size;
  h = h * 31 + (int32_t)((uintptr_t)s->arena ^ ((uintptr_t)s->arena >> 32));
  return h;
}

int64_t jc_ffm_seg_to_string(int64_t obj) {
  FfmSegment *s = ffm_seg_of(obj);
  char buf[256];
  if (s->is_heap) {
    snprintf(buf, sizeof buf, "MemorySegment{ heapBase: Optional[%s] address: 0 limit: %lld }",
             s->heap_obj != 0 && jc_class_of(s->heap_obj) && jc_class_of(s->heap_obj)->name
                 ? jc_class_of(s->heap_obj)->name : "?",
             (long long)s->size);
  } else {
    snprintf(buf, sizeof buf, "MemorySegment{ heapBase: Optional.empty address:%llu limit: %lld }",
             (unsigned long long)(uintptr_t)s->base, (long long)s->size);
  }
  return ffm_str(buf);
}

/* ------------------------------------------------------------- scopes */

int32_t jc_ffm_scope_alive(int64_t obj) {
  if (obj == 0) return 0;
  FfmArena *a = (FfmArena *)ffm_state(obj);
  if (a == NULL) return 0;
  pthread_mutex_lock(&a->lock);
  int32_t alive = a->alive;
  pthread_mutex_unlock(&a->lock);
  return alive;
}

int32_t jc_ffm_scope_equals(int64_t obj, int64_t other) {
  if (obj == other) return 1;
  if (other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || ok->name == NULL ||
      strcmp(ok->name, "java/lang/foreign/MemorySegment$Scope") != 0) return 0;
  return ffm_state(obj) == ffm_state(other);
}

int32_t jc_ffm_scope_hash(int64_t obj) {
  uintptr_t p = (uintptr_t)ffm_state(obj);
  return (int32_t)(p ^ (p >> 32));
}

int64_t jc_ffm_scope_to_string(int64_t obj) {
  (void)obj;
  return ffm_str("MemorySession[shared]");
}

/* --------------------------------------------------------------- upcalls */

struct FfmUpcall {
  int64_t target_mh;
  int64_t fd_obj;
  FfmFuncDesc *fd;
  int32_t nfixed;
  int64_t arena_obj;
  FfmArena *arena;
  FfmLayout *ret;
  FfmLayout **args;
  int32_t nargs;
  char *desc;
  void *code;
  size_t code_size;
  FfmUpcall *next;
};

static void ffm_upcalls_release(FfmUpcall *u) {
  while (u != NULL) {
    FfmUpcall *next = u->next;
    u->next = NULL;
    u->target_mh = 0;
    u->fd_obj = 0;
    u->arena_obj = 0;
    u->arena = NULL;
    GC_FREE(u);
    u = next;
  }
}

static void ffm_arena_finalizer(void *obj, void *cd) {
  (void)cd;
  FfmArena *a = (FfmArena *)obj;
  if (a == NULL) return;
  pthread_mutex_lock(&a->lock);
  a->alive = 0;
  FfmFree *list = a->frees;
  a->frees = NULL;
  FfmUpcall *ups = a->upcalls;
  a->upcalls = NULL;
  a->scope_obj = 0;
  pthread_mutex_unlock(&a->lock);
  ffm_frees_release(list);
  ffm_upcalls_release(ups);
}

typedef struct FfmUpFrame {
  uint64_t gpr[6];
  uint64_t fpr[8];
  uint64_t *stack_args;
  uint64_t closure;
  uint64_t out_gpr[4];
  uint64_t out_fpr[4];
} FfmUpFrame;

#if defined(__x86_64__) && !defined(_WIN32)
#if defined(__APPLE__)
#define FFM_ASM_SYM(name) "_" name
#else
#define FFM_ASM_SYM(name) name
#endif
__asm__(
    ".text\n"
    ".globl " FFM_ASM_SYM("jc_ffm_upcall_trampoline") "\n"
    FFM_ASM_SYM("jc_ffm_upcall_trampoline") ":\n"
    "  pushq %rbp\n"
    "  movq %rsp, %rbp\n"
    "  pushq %rbx\n"
    "  pushq %r12\n"
    "  subq $208, %rsp\n"
    "  movq %rdi, 0(%rsp)\n"
    "  movq %rsi, 8(%rsp)\n"
    "  movq %rdx, 16(%rsp)\n"
    "  movq %rcx, 24(%rsp)\n"
    "  movq %r8, 32(%rsp)\n"
    "  movq %r9, 40(%rsp)\n"
    "  movsd %xmm0, 48(%rsp)\n"
    "  movsd %xmm1, 56(%rsp)\n"
    "  movsd %xmm2, 64(%rsp)\n"
    "  movsd %xmm3, 72(%rsp)\n"
    "  movsd %xmm4, 80(%rsp)\n"
    "  movsd %xmm5, 88(%rsp)\n"
    "  movsd %xmm6, 96(%rsp)\n"
    "  movsd %xmm7, 104(%rsp)\n"
    "  leaq 16(%rbp), %rax\n"
    "  movq %rax, 112(%rsp)\n"
    "  movq %r10, 120(%rsp)\n"
    "  movq %rsp, %rdi\n"
    "  callq " FFM_ASM_SYM("jc_ffm_upcall_handler") "\n"
    "  movq 128(%rsp), %rax\n"
    "  movq 136(%rsp), %rdx\n"
    "  movsd 160(%rsp), %xmm0\n"
    "  movsd 168(%rsp), %xmm1\n"
    "  movsd 176(%rsp), %xmm2\n"
    "  movsd 184(%rsp), %xmm3\n"
    "  addq $208, %rsp\n"
    "  popq %r12\n"
    "  popq %rbx\n"
    "  popq %rbp\n"
    "  retq\n");
#define FFM_UPCALL_ASM 1
extern void jc_ffm_upcall_trampoline(void);
#endif

static void ffm_upcall_handler(FfmUpFrame *fr) {
  FfmUpcall *u = (FfmUpcall *)(uintptr_t)fr->closure;
  if (u == NULL) return;
  jc_abi_type ret_type;
  ffm_layout_to_abi(u->ret, &ret_type);
  jc_abi_type arg_types[FFM_MAX_ARGS];
  jc_abi_signature sig;
  for (int32_t i = 0; i < u->nargs; i++) ffm_layout_to_abi(u->args[i], &arg_types[i]);
  if (jc_abi_classify(JC_ABI_PLATFORM_AUTO, &ret_type, arg_types, u->nargs,
                      u->nfixed, &sig) != 0) {
    return;
  }
  uint8_t argbuf[FFM_MAX_ARGS][128];
  memset(argbuf, 0, sizeof argbuf);
  int32_t by_ref[FFM_MAX_ARGS];
  for (int32_t i = 0; i < FFM_MAX_ARGS; i++) by_ref[i] = 0;
  for (int32_t si = 0; si < sig.nslots; si++) {
    jc_abi_slot *s = &sig.slots[si];
    int32_t ai = s->arg;
    if (ai < 0 || ai >= u->nargs) continue;
    uint64_t bits = 0;
    if (s->by_ref) {
      if (s->kind == JC_ABI_SLOT_GPR) bits = fr->gpr[s->reg];
      else if (s->kind == JC_ABI_SLOT_FPR) bits = fr->fpr[s->reg];
      else if (fr->stack_args != NULL) memcpy(&bits, (uint8_t *)fr->stack_args + s->stack_off, 8);
      by_ref[ai] = 1;
      if (bits != 0) {
        FfmLayout *l = u->args[ai];
        size_t sz = l->size > 0 ? (size_t)l->size : 16;
        if (sz > sizeof(argbuf[ai])) sz = sizeof(argbuf[ai]);
        memcpy(argbuf[ai], (void *)(uintptr_t)bits, sz);
      }
      continue;
    }
    if (s->kind == JC_ABI_SLOT_GPR) bits = fr->gpr[s->reg];
    else if (s->kind == JC_ABI_SLOT_FPR) bits = fr->fpr[s->reg];
    else if (s->kind == JC_ABI_SLOT_STACK && fr->stack_args != NULL) {
      memcpy(&bits, (uint8_t *)fr->stack_args + s->stack_off, s->size);
    }
    if ((int)s->offset + s->size <= (int)sizeof(argbuf[ai]))
      memcpy(argbuf[ai] + s->offset, &bits, s->size);
  }
  int64_t jargs[FFM_MAX_ARGS];
  memset(jargs, 0, sizeof jargs);
  for (int32_t i = 0; i < u->nargs; i++) {
    FfmLayout *l = u->args[i];
    if (l->kind == 0) {
      if (l->carrier == 'A') {
        uint64_t ptr = 0;
        memcpy(&ptr, argbuf[i], 8);
        int64_t target_size = l->has_target && l->target ? l->target->size : 0;
        jargs[i] = ffm_seg_from_address_len(ptr, target_size);
      } else {
        switch (l->carrier) {
          case 'Z': jargs[i] = argbuf[i][0] != 0; break;
          case 'B': jargs[i] = (int64_t)(int8_t)argbuf[i][0]; break;
          case 'C': { uint16_t v = 0; memcpy(&v, argbuf[i], 2); jargs[i] = v; break; }
          case 'S': { int16_t v = 0; memcpy(&v, argbuf[i], 2); jargs[i] = v; break; }
          case 'I': { int32_t v = 0; memcpy(&v, argbuf[i], 4); jargs[i] = v; break; }
          case 'J': { int64_t v = 0; memcpy(&v, argbuf[i], 8); jargs[i] = v; break; }
          case 'F': { uint32_t bits = 0; memcpy(&bits, argbuf[i], 4); jargs[i] = (int64_t)(uint64_t)bits; break; }
          case 'D': { uint64_t bits = 0; memcpy(&bits, argbuf[i], 8); jargs[i] = (int64_t)bits; break; }
        }
      }
    } else {
      size_t sz = l->size > 0 ? (size_t)l->size : 0;
      uint8_t *copy = (uint8_t *)GC_MALLOC(sz > 0 ? sz : 1);
      if (sz > 0) memcpy(copy, argbuf[i], sz);
      jargs[i] = ffm_seg_new_obj(copy, (int64_t)sz, 0, ffm_global_arena(), 1, 0, 0);
    }
  }
  int64_t raw = jc_mh_invoke_raw_desc(u->target_mh, u->desc, jargs, u->nargs);

  uint8_t retbuf[128];
  memset(retbuf, 0, sizeof retbuf);
  if (u->ret != NULL && u->ret->kind != 4) {
    if (u->ret->kind == 0) {
      switch (u->ret->carrier) {
        case 'Z': retbuf[0] = raw != 0; break;
        case 'B': *(int8_t *)retbuf = (int8_t)raw; break;
        case 'C': *(uint16_t *)retbuf = (uint16_t)raw; break;
        case 'S': *(int16_t *)retbuf = (int16_t)raw; break;
        case 'I': *(int32_t *)retbuf = (int32_t)raw; break;
        case 'J': *(int64_t *)retbuf = raw; break;
        case 'F': { uint32_t bits = (uint32_t)raw; memcpy(retbuf, &bits, 4); break; }
        case 'D': { uint64_t bits = (uint64_t)raw; memcpy(retbuf, &bits, 8); break; }
        case 'A': {
          uint64_t p = (uint64_t)ffm_seg_raw_address(raw);
          memcpy(retbuf, &p, 8);
          break;
        }
      }
    } else {
      FfmSegment *s = ffm_seg_of(raw);
      size_t sz = u->ret->size > 0 ? (size_t)u->ret->size : 0;
      if (sz > sizeof(retbuf)) sz = sizeof(retbuf);
      if (sz > 0) {
        uint8_t *p = ffm_seg_ptr(s, 0, (int64_t)sz, 0);
        memcpy(retbuf, p, sz);
      }
    }
  }
  memset(fr->out_gpr, 0, sizeof fr->out_gpr);
  memset(fr->out_fpr, 0, sizeof fr->out_fpr);
  if (u->ret == NULL || u->ret->kind == 4) return;
  if (sig.ret_via_memory) {
    uint64_t hidden = fr->gpr[sig.hidden_ret_gpr < 6 ? sig.hidden_ret_gpr : 0];
    if (hidden != 0 && u->ret->size > 0)
      memcpy((void *)(uintptr_t)hidden, retbuf, (size_t)u->ret->size);
    fr->out_gpr[0] = hidden;
    return;
  }
  for (int32_t i = 0; i < sig.nret; i++) {
    jc_abi_slot *s = &sig.ret_slots[i];
    uint64_t bits = 0;
    if ((int)s->offset + s->size <= (int)sizeof(retbuf))
      memcpy(&bits, retbuf + s->offset, s->size);
    if (s->kind == JC_ABI_SLOT_FPR && s->reg < 4) fr->out_fpr[s->reg] = bits;
    else if (s->kind == JC_ABI_SLOT_GPR && s->reg < 4) fr->out_gpr[s->reg] = bits;
  }
}

void jc_ffm_upcall_handler(FfmUpFrame *fr) { ffm_upcall_handler(fr); }

int64_t jc_ffm_linker_upcall(int64_t linker, int64_t target_mh, int64_t fd_obj,
                             int64_t arena_obj, int64_t opts_arr) {
  (void)linker;
  if (target_mh == 0 || fd_obj == 0 || arena_obj == 0) jc_throw_null();
#ifndef FFM_UPCALL_ASM
  (void)opts_arr;
  ffm_throw("java/lang/UnsupportedOperationException", "FFM upcalls are not supported on this target");
  return 0;
#else
  FfmArena *arena = ffm_arena_of(arena_obj);
  ffm_arena_check(arena);
  FfmFuncDesc *fd = (FfmFuncDesc *)ffm_state(fd_obj);
  FfmUpcall *u = (FfmUpcall *)GC_MALLOC(sizeof(FfmUpcall));
  memset(u, 0, sizeof *u);
  u->target_mh = target_mh;
  u->fd_obj = fd_obj;
  u->fd = fd;
  u->nfixed = ffm_options_nfixed(opts_arr);
  u->arena_obj = arena_obj;
  u->arena = arena;
  u->ret = fd->ret_obj != 0 ? ffm_layout_of(fd->ret_obj) : NULL;
  u->nargs = fd->nargs;
  u->args = (FfmLayout **)GC_MALLOC(sizeof(FfmLayout *) * (size_t)(fd->nargs > 0 ? fd->nargs : 1));
  for (int32_t i = 0; i < fd->nargs; i++) u->args[i] = ffm_layout_of(fd->arg_objs[i]);
  u->desc = ffm_fd_desc_str(fd);
  size_t page = 4096;
  void *mem = NULL;
  size_t map_size = page;
#if defined(_WIN32)
  mem = VirtualAlloc(NULL, page, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
#else
  mem = mmap(NULL, page, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (mem == MAP_FAILED) mem = NULL;
#endif
  if (mem == NULL) {
    ffm_throw("java/lang/OutOfMemoryError", "Upcall trampoline allocation failed");
    return 0;
  }
  uint8_t *p = (uint8_t *)mem;
  uint64_t closure = (uint64_t)(uintptr_t)u;
  uint64_t tramp = (uint64_t)(uintptr_t)(void *)&jc_ffm_upcall_trampoline;
  /* movabs $closure, %r10 ; movabs $tramp, %r11 ; jmp *%r11 */
  p[0] = 0x49; p[1] = 0xBA;
  memcpy(p + 2, &closure, 8);
  p[10] = 0x49; p[11] = 0xBB;
  memcpy(p + 12, &tramp, 8);
  p[20] = 0x41; p[21] = 0xFF; p[22] = 0xE3;
  u->code = mem;
  u->code_size = map_size;
  u->nfixed = ffm_options_nfixed(opts_arr);
  pthread_mutex_lock(&arena->lock);
  if (!arena->alive) {
    pthread_mutex_unlock(&arena->lock);
#ifdef _WIN32
    VirtualFree(mem, 0, MEM_RELEASE);
#else
    munmap(mem, map_size);
#endif
    GC_FREE(u);
    ffm_throw("java/lang/IllegalStateException", "Already closed");
    return 0;
  }
  FfmFree *fr = (FfmFree *)calloc(1, sizeof(FfmFree));
  if (fr != NULL) {
    fr->ptr = mem;
    fr->map_size = map_size;
    fr->kind = 1;
    fr->next = arena->frees;
    arena->frees = fr;
  }
  u->next = arena->upcalls;
  arena->upcalls = u;
  pthread_mutex_unlock(&arena->lock);
  FfmSegment *s = ffm_seg_new((uint8_t *)mem, 0, 0, arena, 1, 0, 0);
  return ffm_seg_wrap(s);
#endif
}
