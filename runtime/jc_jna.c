/* JNA compatibility: NativeLibrary/Function symbol lookup, Pointer/Memory
 * access and by-reference wrappers, plus dynamic proxy dispatch for
 * Native.load interfaces. Calls use the portable C ABI bridge (jc_abi_call). */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifndef RTLD_DEFAULT
#define RTLD_DEFAULT ((void *)0)
#endif

#define JNA_MAX_ARGS 64
#define JNA_DEFAULT_HANDLE ((void *)(intptr_t)-1)

static pthread_mutex_t g_jna_lock = PTHREAD_MUTEX_INITIALIZER;
static JC_THREAD_LOCAL int32_t tls_jna_last_error;

/* --------------------------------------------------------------- helpers */

static int jna_is_subclass(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->name != NULL && strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

static char *jna_utf8(int64_t s) {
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

static int64_t jna_str(const char *s) {
  if (s == NULL) return 0;
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static void jna_throw_unsatisfied(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

/* ------------------------------------------------------------ library load */

static void *jna_dlsym(void *handle, const char *name) {
#ifdef _WIN32
  if (handle == JNA_DEFAULT_HANDLE) {
    return (void *)GetProcAddress(GetModuleHandleA(NULL), name);
  }
  return (void *)GetProcAddress((HMODULE)handle, name);
#else
  if (handle == JNA_DEFAULT_HANDLE) return dlsym(RTLD_DEFAULT, name);
  return dlsym(handle, name);
#endif
}

static void *jna_dlopen(const char *path) {
#ifdef _WIN32
  return (void *)LoadLibraryA(path);
#else
  return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

static void *jna_open_path(const char *path) {
  void *h = NULL;
  if (path == NULL || path[0] == '\0') return NULL;
  if (strchr(path, '/') != NULL || strchr(path, '\\') != NULL) {
    h = jna_dlopen(path);
    if (h == NULL && path[0] != '/' && path[0] != '\\') {
      char rel[4096];
      snprintf(rel, sizeof rel, "./%s", path);
      h = jna_dlopen(rel);
    }
    return h;
  }
  return jna_dlopen(path);
}

static int jna_looks_like_filename(const char *s) {
  size_t n = strlen(s);
  if (strchr(s, '/') != NULL || strchr(s, '\\') != NULL) return 1;
#ifdef _WIN32
  return n > 4 && strcmp(s + n - 4, ".dll") == 0;
#elif defined(__APPLE__)
  return (n > 6 && strcmp(s + n - 6, ".dylib") == 0) ||
         (n > 3 && strcmp(s + n - 3, ".so") == 0);
#else
  return n > 3 && strcmp(s + n - 3, ".so") == 0;
#endif
}

static void *jna_open_library(const char *name, char **err) {
  if (err) *err = NULL;
  if (name == NULL || name[0] == '\0') {
      return NULL;
  }
  if (strcmp(name, "c") == 0 || strcmp(name, "m") == 0 ||
      strcmp(name, "process") == 0) {
    return JNA_DEFAULT_HANDLE;
  }
  if (jna_looks_like_filename(name)) {
    void *h = jna_open_path(name);
    if (h != NULL) return h;
  }
  char candidate[4096];
  void *h = jna_dlopen(name);
  if (h != NULL) return h;
#ifdef _WIN32
  snprintf(candidate, sizeof candidate, "%s.dll", name);
  h = jna_dlopen(candidate);
  if (h != NULL) return h;
#elif defined(__APPLE__)
  snprintf(candidate, sizeof candidate, "lib%s.dylib", name);
  h = jna_dlopen(candidate);
  if (h != NULL) return h;
  snprintf(candidate, sizeof candidate, "%s.dylib", name);
  h = jna_dlopen(candidate);
  if (h != NULL) return h;
#else
  snprintf(candidate, sizeof candidate, "lib%s.so", name);
  h = jna_dlopen(candidate);
  if (h != NULL) return h;
  snprintf(candidate, sizeof candidate, "lib%s.so.6", name);
  h = jna_dlopen(candidate);
  if (h != NULL) return h;
  snprintf(candidate, sizeof candidate, "lib%s.so.0", name);
  h = jna_dlopen(candidate);
  if (h != NULL) return h;
#endif
  /* Search java.library.path and the usual loader environment variables. */
  const char *env_paths[4] = {NULL, NULL, NULL, NULL};
  int nenv = 0;
  const char *jp = getenv("JC_LIBRARY_PATH");
  if (jp != NULL) env_paths[nenv++] = jp;
#ifdef _WIN32
  const char *ld = getenv("PATH");
#elif defined(__APPLE__)
  const char *ld = getenv("DYLD_LIBRARY_PATH");
  if (ld == NULL) ld = getenv("LD_LIBRARY_PATH");
#else
  const char *ld = getenv("LD_LIBRARY_PATH");
#endif
  if (ld != NULL) env_paths[nenv++] = ld;
  int64_t key = jc_string_from_utf8("java.library.path", 17);
  int64_t prop = jc_system_getProperty(key);
  char *dirs_buf = prop != 0 ? jna_utf8(prop) : NULL;
  if (dirs_buf != NULL) env_paths[nenv++] = dirs_buf;

  char libname[2048];
#ifdef _WIN32
  snprintf(libname, sizeof libname, "%s.dll", name);
  const char *sep = ";";
#elif defined(__APPLE__)
  snprintf(libname, sizeof libname, "lib%s.dylib", name);
  const char *sep = ":";
#else
  snprintf(libname, sizeof libname, "lib%s.so", name);
  const char *sep = ":";
#endif
  for (int e = 0; e < nenv; e++) {
    const char *p = env_paths[e];
    while (p != NULL) {
      const char *end = strchr(p, sep[0]);
      size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
      if (len > 0 && len + strlen(libname) + 2 < sizeof candidate) {
        memcpy(candidate, p, len);
        candidate[len] = '\0';
        if (candidate[len - 1] != '/' && candidate[len - 1] != '\\') {
          candidate[len++] = '/';
          candidate[len] = '\0';
        }
        strncat(candidate, libname, sizeof candidate - strlen(candidate) - 1);
        h = jna_dlopen(candidate);
        if (h != NULL) return h;
      }
      if (end == NULL) break;
      p = end + 1;
    }
  }
  if (err) *err = (char *)name;
  return NULL;
}

static void *jna_lookup(void *handle, const char *name, const char *libname) {
  void *fn = jna_dlsym(handle, name);
  if (fn == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "Error looking up function '%s' in %s",
             name != NULL ? name : "(null)", libname != NULL ? libname : "(null)");
    jna_throw_unsatisfied(msg);
  }
  return fn;
}

/* -------------------------------------------------------- Java object helpers */

static uintptr_t jna_ptr_peer(int64_t obj) {
  if (obj == 0) return 0;
  return (uintptr_t)*(int64_t *)((char *)(intptr_t)obj + 8);
}

static int64_t jna_ptr_new(uintptr_t peer) {
  if (peer == 0) return 0;
  jc_class *k = jc_class_for_name("com/sun/jna/Pointer");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = (int64_t)peer;
  return (int64_t)(intptr_t)o;
}

static void jna_ptr_set_peer(int64_t obj, uintptr_t peer) {
  if (obj == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)obj + 8) = (int64_t)peer;
}

/* jna_known_size returns the allocation size for com.sun.jna.Memory objects
 * and -1 for plain Pointer values whose bounds are unknown. */
static int64_t jna_known_size(int64_t obj) {
  if (obj == 0) return -1;
  jc_class *k = jc_class_of(obj);
  if (k != NULL && jna_is_subclass(k, "com/sun/jna/Memory")) {
    return *(int64_t *)((char *)(intptr_t)obj + 16);
  }
  return -1;
}

static int jna_check_bounds(int64_t self, int64_t off, int64_t width) {
  int64_t size = jna_known_size(self);
  if (size < 0) return 1;
  if (off < 0) {
    char msg[64];
    snprintf(msg, sizeof msg, "Invalid offset: %lld", (long long)off);
    jc_class *k = jc_class_for_name("java/lang/IndexOutOfBoundsException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, msg);
    return 0;
  }
  if (width < 0) width = 0;
  if (off > size || width > size - off) {
    char msg[128];
    snprintf(msg, sizeof msg,
             "Bounds exceeds available space : size=%lld, offset=%lld",
             (long long)size, (long long)(off + width));
    jc_class *k = jc_class_for_name("java/lang/IndexOutOfBoundsException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, msg);
    return 0;
  }
  return 1;
}

static uintptr_t jna_byref_addr(int64_t obj) {
  if (obj == 0) return 0;
  int64_t ptrObj = *(int64_t *)((char *)(intptr_t)obj + 8);
  return jna_ptr_peer(ptrObj);
}

static void *jna_byref_alloc(int64_t self, size_t size) {
  if (self == 0) jc_throw_null();
  if (size == 0) size = 1;
  void *mem = calloc(1, size);
  if (mem == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/OutOfMemoryError"), "Native memory");
    return NULL;
  }
  int64_t p = jna_ptr_new((uintptr_t)mem);
  *(int64_t *)((char *)(intptr_t)self + 8) = p;
  return mem;
}

static int64_t jna_make_function(uintptr_t fn, int64_t name) {
  jc_class *k = jc_class_for_name("com/sun/jna/Function");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = (int64_t)fn;
  *(int64_t *)((char *)o + 16) = name;
  return (int64_t)(intptr_t)o;
}

static int64_t jna_make_library(void *handle, int64_t name) {
  jc_class *k = jc_class_for_name("com/sun/jna/NativeLibrary");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = (int64_t)(intptr_t)handle;
  *(int64_t *)((char *)o + 16) = name;
  return (int64_t)(intptr_t)o;
}

/* --------------------------------------------------------- ABI call helpers */

typedef struct {
  uint64_t storage[JNA_MAX_ARGS + 2];
  jc_abi_type types[JNA_MAX_ARGS + 2];
  jc_abi_value vals[JNA_MAX_ARGS + 2];
  int32_t n;
} jna_call_buf;

static void jna_buf_add(jna_call_buf *b, jc_abi_kind ak, int64_t raw) {
  if (b->n >= JNA_MAX_ARGS + 2) return;
  uint64_t slot = 0;
  switch (ak) {
    case JC_ABI_I8: *(int8_t *)&slot = (int8_t)raw; break;
    case JC_ABI_U8: *(uint8_t *)&slot = (uint8_t)raw; break;
    case JC_ABI_I16: *(int16_t *)&slot = (int16_t)raw; break;
    case JC_ABI_U16: *(uint16_t *)&slot = (uint16_t)raw; break;
    case JC_ABI_I32: *(int32_t *)&slot = (int32_t)raw; break;
    case JC_ABI_U32: *(uint32_t *)&slot = (uint32_t)raw; break;
    case JC_ABI_I64: case JC_ABI_U64: case JC_ABI_PTR:
      slot = (uint64_t)raw;
      break;
    case JC_ABI_F32: {
      float f = 0;
      uint32_t bits = (uint32_t)raw;
      memcpy(&f, &bits, sizeof f);
      memcpy(&slot, &f, sizeof f);
      break;
    }
    case JC_ABI_F64: {
      double d = 0;
      memcpy(&d, &raw, sizeof d);
      memcpy(&slot, &d, sizeof d);
      break;
    }
    default: slot = (uint64_t)raw; break;
  }
  b->storage[b->n] = slot;
  b->types[b->n] = jc_abi_scalar(ak);
  b->vals[b->n].data = &b->storage[b->n];
  b->vals[b->n].size = 8;
  b->n++;
}

static jc_abi_kind jna_scalar_kind(char k) {
  switch (k) {
    case 'Z': return JC_ABI_U8;
    case 'B': return JC_ABI_I8;
    case 'C': return JC_ABI_U16;
    case 'S': return JC_ABI_I16;
    case 'I': return JC_ABI_I32;
    case 'J': return JC_ABI_I64;
    case 'F': return JC_ABI_F32;
    case 'D': return JC_ABI_F64;
    case 'V': return JC_ABI_VOID;
    default: return JC_ABI_PTR;
  }
}

static void jna_skip_type(const char **pp, char *kind) {
  const char *p = *pp;
  if (*p == '[') {
    *kind = '[';
    while (*p == '[') p++;
    if (*p == 'L') {
      while (*p != '\0' && *p != ';') p++;
      if (*p == ';') p++;
    } else if (*p != '\0') {
      p++;
    }
    *pp = p;
    return;
  }
  if (*p == 'L') {
    *kind = 'L';
    p++;
    while (*p != '\0' && *p != ';') p++;
    if (*p == ';') p++;
    *pp = p;
    return;
  }
  *kind = *p;
  if (*p != '\0') p++;
  *pp = p;
}

static int64_t jna_object_ptr(int64_t obj, const char *type, size_t typeLen) {
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  const char *kn = k != NULL ? k->name : "";
  if (strcmp(kn, "java/lang/String") == 0) {
    char *u = jna_utf8(obj);
    return (int64_t)(intptr_t)u;
  }
  if (jna_is_subclass(k, "com/sun/jna/Pointer")) {
    return (int64_t)jna_ptr_peer(obj);
  }
  if (jna_is_subclass(k, "com/sun/jna/ptr/PointerType")) {
    return (int64_t)jna_byref_addr(obj);
  }
  if (jna_is_subclass(k, "com/sun/jna/NativeLong")) {
    return *(int64_t *)((char *)(intptr_t)obj + 8);
  }
  if (k != NULL && k->kind == JC_KIND_ARRAY) {
    jc_array *a = (jc_array *)(intptr_t)obj;
    return (int64_t)(intptr_t)a->data;
  }
  /* Unknown object: pass its raw reference as an opaque pointer. */
  (void)type;
  (void)typeLen;
  return (int64_t)(intptr_t)obj;
}

static int64_t jna_read_result(char rk, jc_abi_kind rak,
                               const uint64_t *retstore) {
  if (rak == JC_ABI_VOID) return 0;
  if (rk == 'Z') return (*(const uint8_t *)retstore) != 0;
  if (rk == 'B') return (int64_t)(int8_t)(*(const uint8_t *)retstore);
  if (rk == 'C') { uint16_t v = 0; memcpy(&v, retstore, 2); return v; }
  if (rk == 'S') { int16_t v = 0; memcpy(&v, retstore, 2); return (int64_t)v; }
  if (rk == 'I') { int32_t v = 0; memcpy(&v, retstore, 4); return (int64_t)v; }
  if (rk == 'F') {
    uint32_t bits = 0;
    memcpy(&bits, retstore, 4);
    return (int64_t)(uint64_t)bits;
  }
  if (rk == 'D') {
    int64_t bits = 0;
    memcpy(&bits, retstore, 8);
    return bits;
  }
  int64_t ptr = 0;
  memcpy(&ptr, retstore, sizeof ptr);
  return ptr;
}

/* -------------------------------------------------- Function.invoke* (typed) */

enum {
  JNA_RET_VOID = 0,
  JNA_RET_I32 = 1,
  JNA_RET_I64 = 2,
  JNA_RET_F32 = 3,
  JNA_RET_F64 = 4,
  JNA_RET_PTR = 5,
  JNA_RET_STRING = 6
};

static int64_t jna_call_object_args(uintptr_t fn, int64_t argsObj, int32_t retKind) {
  jna_call_buf b;
  memset(&b, 0, sizeof b);
  jc_array *args = argsObj != 0 ? (jc_array *)(intptr_t)argsObj : NULL;
  int32_t nargs = args != NULL ? args->length : 0;
  for (int32_t i = 0; i < nargs; i++) {
    int64_t a = ((int64_t *)args->data)[i];
    if (a == 0) {
      jna_buf_add(&b, JC_ABI_PTR, 0);
      continue;
    }
    jc_class *k = jc_class_of(a);
    const char *kn = k != NULL ? k->name : "";
    if (strcmp(kn, "java/lang/Integer") == 0 || strcmp(kn, "java/lang/Short") == 0 ||
        strcmp(kn, "java/lang/Byte") == 0 || strcmp(kn, "java/lang/Character") == 0 ||
        strcmp(kn, "java/lang/Boolean") == 0) {
      jna_buf_add(&b, JC_ABI_I32, jc_unbox(a));
    } else if (strcmp(kn, "java/lang/Long") == 0) {
      jna_buf_add(&b, JC_ABI_I64, jc_unbox(a));
    } else if (strcmp(kn, "java/lang/Float") == 0) {
      jna_buf_add(&b, JC_ABI_F32, jc_unbox(a));
    } else if (strcmp(kn, "java/lang/Double") == 0) {
      jna_buf_add(&b, JC_ABI_F64, jc_unbox(a));
    } else if (strcmp(kn, "com/sun/jna/NativeLong") == 0 ||
               jna_is_subclass(k, "com/sun/jna/NativeLong")) {
      jna_buf_add(&b, JC_ABI_I64, *(int64_t *)((char *)(intptr_t)a + 8));
    } else {
      jna_buf_add(&b, JC_ABI_PTR, jna_object_ptr(a, NULL, 0));
    }
  }
  jc_abi_kind rak = JC_ABI_VOID;
  char rk = 'V';
  switch (retKind) {
    case JNA_RET_I32: rak = JC_ABI_I32; rk = 'I'; break;
    case JNA_RET_I64: rak = JC_ABI_I64; rk = 'J'; break;
    case JNA_RET_F32: rak = JC_ABI_F32; rk = 'F'; break;
    case JNA_RET_F64: rak = JC_ABI_F64; rk = 'D'; break;
    case JNA_RET_PTR: case JNA_RET_STRING: rak = JC_ABI_PTR; rk = 'L'; break;
    default: rak = JC_ABI_VOID; rk = 'V'; break;
  }
  jc_abi_type rettype = jc_abi_scalar(rak);
  uint64_t retstore[2] = {0, 0};
  int rc = jc_abi_call((void *)fn, &rettype, b.types, b.n, -1, b.vals, retstore);
  if (rc != 0) {
    jna_throw_unsatisfied("native call ABI is not supported on this target");
    return 0;
  }
  return jna_read_result(rk, rak, retstore);
}

static int64_t jna_box_primitive(char rk, int64_t raw) {
  const char *box = NULL;
  switch (rk) {
    case 'Z': box = "java/lang/Boolean"; raw = raw != 0 ? 1 : 0; break;
    case 'B': box = "java/lang/Byte"; break;
    case 'C': box = "java/lang/Character"; break;
    case 'S': box = "java/lang/Short"; break;
    case 'I': box = "java/lang/Integer"; break;
    case 'J': box = "java/lang/Long"; break;
    case 'F': box = "java/lang/Float"; break;
    case 'D': box = "java/lang/Double"; break;
    default: return 0;
  }
  return jc_box(jc_class_for_name(box), raw);
}

static int64_t jna_convert_return(char rk, int64_t raw) {
  switch (rk) {
    case 'V': return 0;
    case 'Z': case 'B': case 'C': case 'S': case 'I': case 'J': case 'F': case 'D':
      return jna_box_primitive(rk, raw);
    case 'L': case '[': {
      if (raw == 0) return 0;
      /* Callers disambiguate pointer/string returns before boxing. */
      return jna_ptr_new((uintptr_t)raw);
    }
    default: return 0;
  }
}

/* --------------------------------------------------------- proxy invocation */

int64_t jc_jna_proxy_invoke(int64_t self, int64_t proxy, int64_t methodObj,
                            int64_t argsObj) {
  (void)proxy;
  if (self == 0 || methodObj == 0) return 0;
  const char *name = NULL;
  const char *desc = NULL;
  if (!jc_proxy_method_describe(methodObj, &name, &desc)) {
    jc_throw_class(jc_class_for_name("java/lang/UnsatisfiedLinkError"),
                   "JNA handler received an unknown method");
    return 0;
  }
  void *handle = (void *)(intptr_t)*(int64_t *)((char *)(intptr_t)self + 8);
  int64_t libNameObj = *(int64_t *)((char *)(intptr_t)self + 16);
  char *libName = jna_utf8(libNameObj);
  char *mname = name != NULL ? (char *)name : (char *)"";
  /* Object methods are answered by the proxy handler, matching JNA's
   * Library.Handler, instead of being looked up as native symbols. */
  if (desc != NULL && strcmp(mname, "toString") == 0 &&
      strcmp(desc, "()Ljava/lang/String;") == 0) {
    char buf[128];
    snprintf(buf, sizeof buf,
             "Proxy interface to Native Library <null@%llu>",
             (unsigned long long)(uintptr_t)handle);
    return jna_str(buf);
  }
  if (desc != NULL && strcmp(mname, "hashCode") == 0 &&
      strcmp(desc, "()I") == 0) {
    uint64_t p = (uint64_t)(uintptr_t)self;
    return jna_box_primitive('I', (int64_t)(uint32_t)(p ^ (p >> 32)));
  }
  if (desc != NULL && strcmp(mname, "equals") == 0 &&
      strcmp(desc, "(Ljava/lang/Object;)Z") == 0) {
    jc_array *eargs = argsObj != 0 ? (jc_array *)(intptr_t)argsObj : NULL;
    int64_t other = eargs != NULL && eargs->length > 0
                        ? ((int64_t *)eargs->data)[0]
                        : 0;
    int32_t eq = other == proxy;
    if (!eq && other != 0) {
      jc_class *ok = jc_class_of(other);
      if (jc_proxy_is_proxy((int64_t)(intptr_t)ok)) {
        eq = jc_proxy_get_handler(other) == self;
      }
    }
    return jna_box_primitive('Z', eq ? 1 : 0);
  }
  void *fn = jna_dlsym(handle, mname);
  if (fn == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "Error looking up function '%s' in %s",
             mname, libName != NULL ? libName : "(null)");
    jna_throw_unsatisfied(msg);
    return 0;
  }
  jc_array *args = argsObj != 0 ? (jc_array *)(intptr_t)argsObj : NULL;
  jna_call_buf b;
  memset(&b, 0, sizeof b);
  const char *p = desc != NULL ? strchr(desc, '(') : NULL;
  if (p != NULL) p++;
  int32_t ai = 0;
  while (p != NULL && *p != '\0' && *p != ')') {
    const char *start = p;
    char tk = 0;
    jna_skip_type(&p, &tk);
    size_t tlen = (size_t)(p - start);
    int64_t arg = args != NULL && ai < args->length ? ((int64_t *)args->data)[ai] : 0;
    if (tk == 'Z' || tk == 'B' || tk == 'C' || tk == 'S' || tk == 'I') {
      jna_buf_add(&b, jna_scalar_kind(tk), arg != 0 ? jc_unbox(arg) : 0);
    } else if (tk == 'J') {
      jna_buf_add(&b, JC_ABI_I64, arg != 0 ? jc_unbox(arg) : 0);
    } else if (tk == 'F') {
      jna_buf_add(&b, JC_ABI_F32, arg != 0 ? jc_unbox(arg) : 0);
    } else if (tk == 'D') {
      jna_buf_add(&b, JC_ABI_F64, arg != 0 ? jc_unbox(arg) : 0);
    } else {
      jna_buf_add(&b, JC_ABI_PTR, jna_object_ptr(arg, start, tlen));
    }
    ai++;
  }
  char rk = 'V';
  if (p != NULL && *p == ')') {
    const char *rp = p + 1;
    if (*rp != '\0') {
      jna_skip_type(&rp, &rk);
      if (rk == '[') rk = '[';
    }
  }
  jc_abi_kind rak = rk == 'V' ? JC_ABI_VOID : jna_scalar_kind(rk);
  jc_abi_type rettype = jc_abi_scalar(rak);
  uint64_t retstore[2] = {0, 0};
  int rc = jc_abi_call(fn, &rettype, b.types, b.n, -1, b.vals, retstore);
  if (rc != 0) {
    jna_throw_unsatisfied("native call ABI is not supported on this target");
    return 0;
  }
  int64_t raw = jna_read_result(rk, rak, retstore);
  if (rk == 'V') return 0;
  if (rk == 'L' || rk == '[') {
    if (raw == 0) return 0;
    int isString = 0;
    if (desc != NULL && p != NULL) {
      const char *rp = p + 1;
      char tmpk = 0;
      const char *rs = rp;
      jna_skip_type(&rp, &tmpk);
      size_t rl = (size_t)(rp - rs);
      if (rl == 18 && memcmp(rs, "Ljava/lang/String;", 18) == 0) isString = 1;
    }
    if (isString) return jna_str((const char *)(intptr_t)raw);
    if (rk == '[') return 0;
    return jna_ptr_new((uintptr_t)raw);
  }
  return jna_convert_return(rk, raw);
}

/* ------------------------------------------------------ NativeLibrary/load */

static int64_t jna_open_for_handler(int64_t nameObj) {
  char *name = jna_utf8(nameObj);
  char *err = NULL;
  void *h = jna_open_library(name, &err);
  if (h == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "Unable to load library '%s'", name != NULL ? name : "(null)");
    jna_throw_unsatisfied(msg);
    return 0;
  }
  jc_class *hk = jc_class_for_name("com/sun/jna/JnaHandler");
  if (hk == NULL) {
    jna_throw_unsatisfied("JNA handler class is unavailable");
    return 0;
  }
  jc_object *handler = (jc_object *)jc_alloc(hk);
  *(int64_t *)((char *)handler + 8) = (int64_t)(intptr_t)h;
  *(int64_t *)((char *)handler + 16) = nameObj;
  return jc_proxy_new((int64_t)(intptr_t)handler);
}

int64_t jc_jna_native_load2(int64_t lib, int64_t iface) {
  (void)iface;
  if (lib == 0) jc_throw_null();
  return jna_open_for_handler(lib);
}
int64_t jc_jna_native_load1(int64_t iface) {
  if (iface == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)iface;
  const char *n = k != NULL ? k->name : "c";
  const char *base = strrchr(n, '/');
  base = base != NULL ? base + 1 : n;
  size_t bl = strlen(base);
  char *lib = (char *)GC_MALLOC(bl + 1);
  for (size_t i = 0; i < bl; i++) lib[i] = (char)tolower((unsigned char)base[i]);
  lib[bl] = '\0';
  return jna_open_for_handler(jna_str(lib));
}
int64_t jc_jna_native_load3(int64_t lib, int64_t iface, int64_t opts) {
  (void)opts;
  return jc_jna_native_load2(lib, iface);
}
int64_t jc_jna_native_load2_map(int64_t iface, int64_t opts) {
  (void)opts;
  return jc_jna_native_load1(iface);
}

int32_t jc_jna_native_getLastError(void) { return tls_jna_last_error; }
void jc_jna_native_setLastError(int32_t err) { tls_jna_last_error = err; }

static int32_t jna_type_size(const char *name) {
  if (name == NULL) return 0;
  if (strcmp(name, "int") == 0 || strcmp(name, "java/lang/Integer") == 0 ||
      strcmp(name, "float") == 0 || strcmp(name, "java/lang/Float") == 0)
    return 4;
  if (strcmp(name, "long") == 0 || strcmp(name, "java/lang/Long") == 0 ||
      strcmp(name, "double") == 0 || strcmp(name, "java/lang/Double") == 0 ||
      strcmp(name, "com/sun/jna/Pointer") == 0 || name[0] == '[')
    return 8;
  if (strcmp(name, "short") == 0 || strcmp(name, "java/lang/Short") == 0 ||
      strcmp(name, "char") == 0 || strcmp(name, "java/lang/Character") == 0)
    return 2;
  if (strcmp(name, "byte") == 0 || strcmp(name, "java/lang/Byte") == 0 ||
      strcmp(name, "boolean") == 0 || strcmp(name, "java/lang/Boolean") == 0)
    return 1;
  return 0;
}

int32_t jc_jna_native_getNativeSize(int64_t clsObj) {
  if (clsObj == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)clsObj;
  return jna_type_size(k != NULL ? k->name : NULL);
}
int32_t jc_jna_native_isSupportedNativeType(int64_t clsObj) {
  return jc_jna_native_getNativeSize(clsObj) > 0;
}

int64_t jc_jna_library_get_instance(int64_t nameObj) {
  if (nameObj == 0) jc_throw_null();
  char *name = jna_utf8(nameObj);
  char *err = NULL;
  void *h = jna_open_library(name, &err);
  if (h == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "Unable to load library '%s'", name != NULL ? name : "(null)");
    jna_throw_unsatisfied(msg);
    return 0;
  }
  return jna_make_library(h, nameObj);
}
int64_t jc_jna_library_get_process(void) {
  return jna_make_library(JNA_DEFAULT_HANDLE, jna_str("process"));
}
int64_t jc_jna_library_getName(int64_t self) {
  if (self == 0) return jna_str("");
  int64_t n = *(int64_t *)((char *)(intptr_t)self + 16);
  return n != 0 ? n : jna_str("");
}
int64_t jc_jna_library_get_function(int64_t self, int64_t nameObj) {
  if (self == 0 || nameObj == 0) jc_throw_null();
  void *h = (void *)(intptr_t)*(int64_t *)((char *)(intptr_t)self + 8);
  int64_t libNameObj = *(int64_t *)((char *)(intptr_t)self + 16);
  char *libName = jna_utf8(libNameObj);
  char *fnName = jna_utf8(nameObj);
  void *fn = fnName != NULL ? jna_lookup(h, fnName, libName) : NULL;
  return jna_make_function((uintptr_t)fn, nameObj);
}
int64_t jc_jna_library_get_function_enc(int64_t self, int64_t nameObj,
                                         int32_t flags, int64_t enc) {
  (void)flags; (void)enc;
  return jc_jna_library_get_function(self, nameObj);
}
int64_t jc_jna_library_get_global(int64_t self, int64_t nameObj) {
  if (self == 0 || nameObj == 0) jc_throw_null();
  void *h = (void *)(intptr_t)*(int64_t *)((char *)(intptr_t)self + 8);
  char *sym = jna_utf8(nameObj);
  void *p = sym != NULL ? jna_dlsym(h, sym) : NULL;
  if (p == NULL) {
    jna_throw_unsatisfied("Error looking up global variable");
    return 0;
  }
  return jna_ptr_new((uintptr_t)p);
}
void jc_jna_noop(int64_t self) { (void)self; }

int64_t jc_jna_function_get2(int64_t libObj, int64_t nameObj) {
  return jc_jna_library_get_function(jc_jna_library_get_instance(libObj), nameObj);
}
int64_t jc_jna_function_get3(int64_t libObj, int64_t nameObj, int32_t flags) {
  (void)flags;
  return jc_jna_function_get2(libObj, nameObj);
}
int64_t jc_jna_function_get4(int64_t libObj, int64_t nameObj, int32_t flags, int64_t enc) {
  (void)flags; (void)enc;
  return jc_jna_function_get2(libObj, nameObj);
}
int64_t jc_jna_function_getName(int64_t self) {
  if (self == 0) return jna_str("");
  int64_t n = *(int64_t *)((char *)(intptr_t)self + 16);
  return n != 0 ? n : jna_str("");
}
int64_t jc_jna_function_toString(int64_t self) {
  char buf[128];
  snprintf(buf, sizeof buf, "native function@0x%llx",
           (unsigned long long)jna_ptr_peer(self));
  return jna_str(buf);
}
int32_t jc_jna_function_invoke_int(int64_t self, int64_t args) {
  return (int32_t)jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_I32);
}
int64_t jc_jna_function_invoke_long(int64_t self, int64_t args) {
  return jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_I64);
}
int64_t jc_jna_function_invoke_float(int64_t self, int64_t args) {
  return jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_F32);
}
int64_t jc_jna_function_invoke_double(int64_t self, int64_t args) {
  return jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_F64);
}
int64_t jc_jna_function_invoke_pointer(int64_t self, int64_t args) {
  int64_t raw = jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_PTR);
  return raw != 0 ? jna_ptr_new((uintptr_t)raw) : 0;
}
int64_t jc_jna_function_invoke_string(int64_t self, int64_t args, int32_t wide) {
  (void)wide;
  int64_t raw = jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_STRING);
  if (raw == 0) return 0;
  return jna_str((const char *)(intptr_t)raw);
}
void jc_jna_function_invoke_void(int64_t self, int64_t args) {
  (void)jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_VOID);
}
int64_t jc_jna_function_invoke_class(int64_t self, int64_t clsObj, int64_t args) {
  if (clsObj == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)clsObj;
  const char *n = k != NULL ? k->name : "";
  if (strcmp(n, "void") == 0 || strcmp(n, "java/lang/Void") == 0) {
    jc_jna_function_invoke_void(self, args);
    return 0;
  }
  if (strcmp(n, "java/lang/String") == 0) return jc_jna_function_invoke_string(self, args, 0);
  if (strcmp(n, "com/sun/jna/Pointer") == 0 ||
      jna_is_subclass(k, "com/sun/jna/Pointer")) {
    return jc_jna_function_invoke_pointer(self, args);
  }
  if (strcmp(n, "int") == 0 || strcmp(n, "java/lang/Integer") == 0 ||
      strcmp(n, "short") == 0 || strcmp(n, "java/lang/Short") == 0 ||
      strcmp(n, "byte") == 0 || strcmp(n, "java/lang/Byte") == 0 ||
      strcmp(n, "char") == 0 || strcmp(n, "java/lang/Character") == 0 ||
      strcmp(n, "boolean") == 0 || strcmp(n, "java/lang/Boolean") == 0) {
    int32_t v = jc_jna_function_invoke_int(self, args);
    const char *box = "java/lang/Integer";
    if (strstr(n, "Short") || strcmp(n, "short") == 0) box = "java/lang/Short";
    else if (strstr(n, "Byte") || strcmp(n, "byte") == 0) box = "java/lang/Byte";
    else if (strstr(n, "Character") || strcmp(n, "char") == 0) box = "java/lang/Character";
    else if (strstr(n, "Boolean") || strcmp(n, "boolean") == 0) box = "java/lang/Boolean";
    return jc_box(jc_class_for_name(box), v);
  }
  if (strcmp(n, "long") == 0 || strcmp(n, "java/lang/Long") == 0) {
    return jc_box(jc_class_for_name("java/lang/Long"), jc_jna_function_invoke_long(self, args));
  }
  if (strcmp(n, "float") == 0 || strcmp(n, "java/lang/Float") == 0) {
    return jc_box(jc_class_for_name("java/lang/Float"), jc_jna_function_invoke_float(self, args));
  }
  if (strcmp(n, "double") == 0 || strcmp(n, "java/lang/Double") == 0) {
    return jc_box(jc_class_for_name("java/lang/Double"), jc_jna_function_invoke_double(self, args));
  }
  int64_t raw = jna_call_object_args(jna_ptr_peer(self), args, JNA_RET_PTR);
  return raw != 0 ? jna_ptr_new((uintptr_t)raw) : 0;
}
int64_t jc_jna_function_invoke_class3(int64_t self, int64_t clsObj,
                                       int64_t args, int64_t opts) {
  (void)opts;
  return jc_jna_function_invoke_class(self, clsObj, args);
}

/* ---------------------------------------------------------------- Pointer */

void jc_jna_pointer_init(int64_t self, int64_t peer) { jna_ptr_set_peer(self, (uintptr_t)peer); }
int64_t jc_jna_pointer_create(int64_t peer) { return jna_ptr_new((uintptr_t)peer); }
int64_t jc_jna_pointer_create_i(int32_t peer) { return jna_ptr_new((uintptr_t)(uint32_t)peer); }
int64_t jc_jna_pointer_nativeValue(int64_t p) { return (int64_t)jna_ptr_peer(p); }

int64_t jc_jna_pointer_share(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 0)) return 0;
  return jna_ptr_new(jna_ptr_peer(self) + (uintptr_t)off);
}
int64_t jc_jna_pointer_share_len(int64_t self, int64_t off, int64_t len) {
  if (!jna_check_bounds(self, off, len)) return 0;
  return jna_ptr_new(jna_ptr_peer(self) + (uintptr_t)off);
}
int32_t jc_jna_pointer_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (self == 0 || other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (!jna_is_subclass(ok, "com/sun/jna/Pointer")) return 0;
  return jna_ptr_peer(self) == jna_ptr_peer(other) ? 1 : 0;
}
int32_t jc_jna_pointer_hashCode(int64_t self) {
  uint64_t p = (uint64_t)jna_ptr_peer(self);
  return (int32_t)(p ^ (p >> 32));
}
int64_t jc_jna_pointer_toString(int64_t self) {
  char buf[64];
  snprintf(buf, sizeof buf, "native@0x%llx", (unsigned long long)jna_ptr_peer(self));
  return jna_str(buf);
}
void jc_jna_pointer_clear(int64_t self, int64_t len) {
  if (len <= 0) return;
  if (!jna_check_bounds(self, 0, len)) return;
  memset((void *)jna_ptr_peer(self), 0, (size_t)len);
}
void jc_jna_pointer_setMemory(int64_t self, int64_t off, int64_t len, int32_t val) {
  if (len <= 0) return;
  if (!jna_check_bounds(self, off, len)) return;
  memset((void *)(jna_ptr_peer(self) + (uintptr_t)off), (int)(int8_t)val, (size_t)len);
}
int32_t jc_jna_pointer_getByte(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 1)) return 0;
  int8_t v = 0; memcpy(&v, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 1); return v;
}
int32_t jc_jna_pointer_getShort(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 2)) return 0;
  int16_t v = 0; memcpy(&v, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 2); return v;
}
int32_t jc_jna_pointer_getChar(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 2)) return 0;
  uint16_t v = 0; memcpy(&v, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 2); return v;
}
int32_t jc_jna_pointer_getInt(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 4)) return 0;
  int32_t v = 0; memcpy(&v, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 4); return v;
}
int64_t jc_jna_pointer_getLong(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 8)) return 0;
  int64_t v = 0; memcpy(&v, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 8); return v;
}
int64_t jc_jna_pointer_getFloat(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 4)) return 0;
  float f = 0; memcpy(&f, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 4);
  uint32_t bits = 0; memcpy(&bits, &f, 4); return (int64_t)(uint64_t)bits;
}
int64_t jc_jna_pointer_getDouble(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 8)) return 0;
  int64_t bits = 0; memcpy(&bits, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 8); return bits;
}
int64_t jc_jna_pointer_getPointer(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 8)) return 0;
  int64_t raw = 0; memcpy(&raw, (void *)(jna_ptr_peer(self) + (uintptr_t)off), 8);
  return raw != 0 ? jna_ptr_new((uintptr_t)raw) : 0;
}
int64_t jc_jna_pointer_getString(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, 1)) return 0;
  const char *s = (const char *)(jna_ptr_peer(self) + (uintptr_t)off);
  return s != NULL ? jna_str(s) : 0;
}
int64_t jc_jna_pointer_getString_enc(int64_t self, int64_t off, int64_t enc) {
  (void)enc;
  return jc_jna_pointer_getString(self, off);
}
void jc_jna_pointer_setByte(int64_t self, int64_t off, int32_t v) {
  if (!jna_check_bounds(self, off, 1)) return;
  int8_t b = (int8_t)v; memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &b, 1);
}
void jc_jna_pointer_setShort(int64_t self, int64_t off, int32_t v) {
  if (!jna_check_bounds(self, off, 2)) return;
  int16_t x = (int16_t)v; memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &x, 2);
}
void jc_jna_pointer_setChar(int64_t self, int64_t off, int32_t v) {
  if (!jna_check_bounds(self, off, 2)) return;
  uint16_t x = (uint16_t)v; memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &x, 2);
}
void jc_jna_pointer_setInt(int64_t self, int64_t off, int32_t v) {
  if (!jna_check_bounds(self, off, 4)) return;
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &v, 4);
}
void jc_jna_pointer_setLong(int64_t self, int64_t off, int64_t v) {
  if (!jna_check_bounds(self, off, 8)) return;
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &v, 8);
}
void jc_jna_pointer_setFloat(int64_t self, int64_t off, int64_t bits) {
  if (!jna_check_bounds(self, off, 4)) return;
  uint32_t u = (uint32_t)bits; float f = 0; memcpy(&f, &u, 4);
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &f, 4);
}
void jc_jna_pointer_setDouble(int64_t self, int64_t off, int64_t bits) {
  if (!jna_check_bounds(self, off, 8)) return;
  double d = 0; memcpy(&d, &bits, 8);
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &d, 8);
}
void jc_jna_pointer_setPointer(int64_t self, int64_t off, int64_t ptrObj) {
  if (!jna_check_bounds(self, off, 8)) return;
  int64_t raw = (int64_t)jna_ptr_peer(ptrObj);
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), &raw, 8);
}
void jc_jna_pointer_setString(int64_t self, int64_t off, int64_t strObj) {
  char *u = jna_utf8(strObj);
  if (u == NULL) return;
  int64_t width = (int64_t)strlen(u) + 1;
  if (!jna_check_bounds(self, off, width)) return;
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), u, (size_t)width);
}
void jc_jna_pointer_setString_enc(int64_t self, int64_t off, int64_t strObj, int64_t enc) {
  (void)enc;
  jc_jna_pointer_setString(self, off, strObj);
}

static int64_t jna_wstr_from_wchar(const wchar_t *ws) {
  size_t cap = 1;
  for (size_t i = 0; ws[i] != 0; i++) {
    uint32_t cp = (uint32_t)ws[i];
    if (sizeof(wchar_t) == 2 && cp >= 0xD800 && cp <= 0xDBFF && ws[i + 1] != 0) {
      uint32_t lo = (uint32_t)ws[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
        i++;
      }
    }
    cap += cp < 0x80 ? 1 : (cp < 0x800 ? 2 : (cp < 0x10000 ? 3 : 4));
  }
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  for (size_t i = 0; ws[i] != 0; i++) {
    uint32_t cp = (uint32_t)ws[i];
    if (sizeof(wchar_t) == 2 && cp >= 0xD800 && cp <= 0xDBFF && ws[i + 1] != 0) {
      uint32_t lo = (uint32_t)ws[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
        i++;
      }
    }
    if (cp < 0x80) {
      out[n++] = (char)cp;
    } else if (cp < 0x800) {
      out[n++] = (char)(0xC0 | (cp >> 6));
      out[n++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out[n++] = (char)(0xE0 | (cp >> 12));
      out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (cp & 0x3F));
    } else {
      out[n++] = (char)(0xF0 | (cp >> 18));
      out[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (cp & 0x3F));
    }
  }
  return jc_string_from_utf8(out, (int32_t)n);
}

static size_t jna_wstr_units(int64_t strObj, wchar_t *out) {
  size_t units = 0;
  if (strObj != 0) {
    jc_string *str = (jc_string *)(intptr_t)strObj;
    for (int32_t i = 0; i < str->length; i++) {
      uint32_t cp = str->chars[i];
      if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < str->length) {
        uint32_t lo = str->chars[i + 1];
        if (lo >= 0xDC00 && lo <= 0xDFFF) {
          cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          i++;
        }
      }
      if (sizeof(wchar_t) == 2 && cp > 0xFFFF) {
        if (out != NULL) {
          out[units++] = (wchar_t)(0xD800 + ((cp - 0x10000) >> 10));
          out[units++] = (wchar_t)(0xDC00 + ((cp - 0x10000) & 0x3FF));
        } else {
          units += 2;
        }
      } else if (out != NULL) {
        out[units++] = (wchar_t)cp;
      } else {
        units++;
      }
    }
  }
  if (out != NULL) out[units] = 0;
  return units;
}

int64_t jc_jna_pointer_getWideString(int64_t self, int64_t off) {
  if (!jna_check_bounds(self, off, (int64_t)sizeof(wchar_t))) return 0;
  const wchar_t *ws = (const wchar_t *)(jna_ptr_peer(self) + (uintptr_t)off);
  return jna_wstr_from_wchar(ws);
}

void jc_jna_pointer_setWideString(int64_t self, int64_t off, int64_t strObj) {
  size_t units = jna_wstr_units(strObj, NULL);
  int64_t width = (int64_t)(units + 1) * (int64_t)sizeof(wchar_t);
  if (!jna_check_bounds(self, off, width)) return;
  wchar_t *dst = (wchar_t *)GC_MALLOC((units + 1) * sizeof(wchar_t));
  jna_wstr_units(strObj, dst);
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off), dst, (size_t)width);
}

int64_t jc_jna_pointer_getNativeLong(int64_t self, int64_t off) {
  int64_t v = jc_jna_pointer_getLong(self, off);
  jc_class *k = jc_class_for_name("com/sun/jna/NativeLong");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  *(int64_t *)((char *)(intptr_t)o + 8) = v;
  return o;
}

int64_t jc_jna_pointer_getStringArray(int64_t self, int64_t off, int32_t len) {
  if (len < 0) {
    len = 0;
    if (jna_check_bounds(self, off, 8)) {
      while (len < 4096) {
        int64_t p = *(int64_t *)((char *)(jna_ptr_peer(self) + (uintptr_t)off) + (size_t)len * sizeof(void *));
        if (p == 0) break;
        len++;
      }
    }
  }
  int64_t arrObj = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[Ljava/lang/String;"), len, 8);
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  if (len > 0 && jna_check_bounds(self, off, (int64_t)len * (int64_t)sizeof(void *))) {
    for (int32_t i = 0; i < len; i++) {
      int64_t p = *(int64_t *)((char *)(jna_ptr_peer(self) + (uintptr_t)off) + (size_t)i * sizeof(void *));
      int64_t s = p != 0 ? jna_str((const char *)(intptr_t)p) : 0;
      *(int64_t *)((char *)a->data + (size_t)i * 8) = s;
    }
  }
  return arrObj;
}

int64_t jc_jna_native_toString_bytes(int64_t arrObj) {
  if (arrObj == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  return jc_string_from_utf8((const char *)a->data, a->length);
}

int64_t jc_jna_native_toString_bytes_str(int64_t arrObj, int64_t enc) {
  (void)enc;
  return jc_jna_native_toString_bytes(arrObj);
}

int64_t jc_jna_native_toString_bytes_cs(int64_t arrObj, int64_t cs) {
  if (arrObj == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  return jc_charset_decode_bytes_obj((const uint8_t *)a->data, a->length, cs);
}

int64_t jc_jna_native_toString_chars(int64_t arrObj) {
  if (arrObj == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  jc_string *s = (jc_string *)jc_alloc(jc_class_for_name("java/lang/String"));
  s->length = a->length;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(a->length > 0 ? a->length : 1));
  if (a->length > 0) memcpy(s->chars, a->data, sizeof(uint16_t) * (size_t)a->length);
  return (int64_t)(intptr_t)s;
}

int64_t jc_jna_native_getDefaultStringEncoding(void) { return jna_str("UTF-8"); }
int64_t jc_jna_native_getStringEncoding(int64_t cls) {
  (void)cls;
  return jna_str("UTF-8");
}
int64_t jc_jna_native_getBytes_utf8(int64_t s) { return jc_str_getbytes_utf8(s); }
int64_t jc_jna_native_getBytes_enc(int64_t s, int64_t enc) {
  (void)enc;
  return jc_str_getbytes_utf8(s);
}
int64_t jc_jna_native_getBytes_cs(int64_t s, int64_t cs) {
  return jc_str_getbytes_cs(s, cs);
}

int64_t jc_jna_function_valueOf(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Boolean"), v ? 1 : 0);
}

void jc_jna_pointer_read_arr(int64_t self, int64_t off, int64_t arrObj,
                             int32_t idx, int32_t len) {
  if (arrObj == 0 || len <= 0) return;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  if (idx < 0 || idx + len > a->length) return;
  int64_t width = (int64_t)len * (int64_t)a->elem_size;
  if (!jna_check_bounds(self, off, width)) return;
  memcpy(a->data + (size_t)idx * (size_t)a->elem_size,
         (void *)(jna_ptr_peer(self) + (uintptr_t)off),
         (size_t)width);
}
void jc_jna_pointer_write_arr(int64_t self, int64_t off, int64_t arrObj,
                              int32_t idx, int32_t len) {
  if (arrObj == 0 || len <= 0) return;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  if (idx < 0 || idx + len > a->length) return;
  int64_t width = (int64_t)len * (int64_t)a->elem_size;
  if (!jna_check_bounds(self, off, width)) return;
  memcpy((void *)(jna_ptr_peer(self) + (uintptr_t)off),
         a->data + (size_t)idx * (size_t)a->elem_size,
         (size_t)width);
}

static int64_t jna_pointer_get_array_kind(int64_t self, int64_t off, int32_t len,
                                          const char *cls, int32_t elem) {
  if (len < 0) len = 0;
  if (len > 0 && !jna_check_bounds(self, off, (int64_t)len * (int64_t)elem))
    return 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name(cls), len, elem);
  if (len > 0) {
    memcpy(a->data, (void *)(jna_ptr_peer(self) + (uintptr_t)off),
           (size_t)len * (size_t)elem);
  }
  return (int64_t)(intptr_t)a;
}
int64_t jc_jna_pointer_get_array(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[B", 1);
}
int64_t jc_jna_pointer_get_array_c(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[C", 2);
}
int64_t jc_jna_pointer_get_array_s(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[S", 2);
}
int64_t jc_jna_pointer_get_array_i(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[I", 4);
}
int64_t jc_jna_pointer_get_array_l(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[J", 8);
}
int64_t jc_jna_pointer_get_array_f(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[F", 4);
}
int64_t jc_jna_pointer_get_array_d(int64_t self, int64_t off, int32_t len) {
  return jna_pointer_get_array_kind(self, off, len, "[D", 8);
}

/* ----------------------------------------------------------------- Memory */

typedef struct jna_memory_owner {
  void *ptr;
} jna_memory_owner;

static void jna_memory_owner_finalize(void *obj, void *cd) {
  (void)cd;
  jna_memory_owner *o = (jna_memory_owner *)obj;
  if (o != NULL && o->ptr != NULL) {
    free(o->ptr);
    o->ptr = NULL;
  }
}

static jna_memory_owner *jna_memory_owner_of(int64_t self) {
  if (self == 0) return NULL;
  return *(jna_memory_owner **)((char *)(intptr_t)self + 24);
}

void jc_jna_memory_init(int64_t self, int64_t size) {
  if (self == 0) jc_throw_null();
  if (size <= 0) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "Allocation size must be greater than zero");
    return;
  }
  void *mem = calloc(1, (size_t)size);
  if (mem == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/OutOfMemoryError"), "Native memory");
    return;
  }
  jna_memory_owner *owner = (jna_memory_owner *)GC_MALLOC(sizeof *owner);
  if (owner != NULL) {
    owner->ptr = mem;
#ifndef JC_NO_GC
    GC_register_finalizer_no_order(owner, jna_memory_owner_finalize, NULL, NULL, NULL);
#endif
  }
  *(jna_memory_owner **)((char *)(intptr_t)self + 24) = owner;
  *(int64_t *)((char *)(intptr_t)self + 8) = (int64_t)(intptr_t)mem;
  *(int64_t *)((char *)(intptr_t)self + 16) = size;
}
void jc_jna_memory_init_flag(int64_t self, int64_t size, int32_t clear) {
  jc_jna_memory_init(self, size);
  if (clear && self != 0) {
    uintptr_t p = jna_ptr_peer(self);
    if (p != 0) memset((void *)p, 0, (size_t)size);
  }
}
void jc_jna_memory_close(int64_t self) {
  if (self == 0) return;
  uintptr_t p = jna_ptr_peer(self);
  if (p != 0 && *(int64_t *)((char *)(intptr_t)self + 16) > 0) {
    free((void *)p);
  }
  jna_memory_owner *owner = jna_memory_owner_of(self);
  if (owner != NULL) owner->ptr = NULL;
  *(int64_t *)((char *)(intptr_t)self + 8) = 0;
  *(int64_t *)((char *)(intptr_t)self + 16) = 0;
}
void jc_jna_memory_clear(int64_t self) {
  if (self == 0) return;
  int64_t size = *(int64_t *)((char *)(intptr_t)self + 16);
  uintptr_t p = jna_ptr_peer(self);
  if (p != 0 && size > 0) memset((void *)p, 0, (size_t)size);
}
int64_t jc_jna_memory_size(int64_t self) {
  if (self == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)self + 16);
}
int32_t jc_jna_memory_valid(int64_t self) {
  return jna_ptr_peer(self) != 0 ? 1 : 0;
}

/* -------------------------------------------------- PointerType/ByReference */

int64_t jc_jna_pointertype_get(int64_t self) {
  if (self == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)self + 8);
}
void jc_jna_byref_init(int64_t self, int32_t size) {
  jna_byref_alloc(self, (size_t)(size > 0 ? size : 1));
}

void jc_jna_pointerbyref_init(int64_t self, int64_t val) {
  void *mem = jna_byref_alloc(self, sizeof(void *));
  if (mem != NULL) *(void **)mem = (void *)jna_ptr_peer(val);
}
int64_t jc_jna_pointerbyref_get(int64_t self) {
  uintptr_t raw = self != 0 ? *(uintptr_t *)jna_byref_addr(self) : 0;
  return raw != 0 ? jna_ptr_new(raw) : 0;
}
void jc_jna_pointerbyref_set(int64_t self, int64_t val) {
  if (self == 0) return;
  *(void **)jna_byref_addr(self) = (void *)jna_ptr_peer(val);
}

void jc_jna_intbyref_init(int64_t self, int32_t v) {
  int32_t *p = (int32_t *)jna_byref_alloc(self, 4);
  if (p != NULL) *p = v;
}
int32_t jc_jna_intbyref_get(int64_t self) {
  return self != 0 ? *(int32_t *)jna_byref_addr(self) : 0;
}
void jc_jna_intbyref_set(int64_t self, int32_t v) {
  if (self != 0) *(int32_t *)jna_byref_addr(self) = v;
}

void jc_jna_longbyref_init(int64_t self, int64_t v) {
  int64_t *p = (int64_t *)jna_byref_alloc(self, 8);
  if (p != NULL) *p = v;
}
int64_t jc_jna_longbyref_get(int64_t self) {
  return self != 0 ? *(int64_t *)jna_byref_addr(self) : 0;
}
void jc_jna_longbyref_set(int64_t self, int64_t v) {
  if (self != 0) *(int64_t *)jna_byref_addr(self) = v;
}

void jc_jna_bytebyref_init(int64_t self, int32_t v) {
  int8_t *p = (int8_t *)jna_byref_alloc(self, 1);
  if (p != NULL) *p = (int8_t)v;
}
int32_t jc_jna_bytebyref_get(int64_t self) {
  return self != 0 ? *(int8_t *)jna_byref_addr(self) : 0;
}
void jc_jna_bytebyref_set(int64_t self, int32_t v) {
  if (self != 0) *(int8_t *)jna_byref_addr(self) = (int8_t)v;
}

void jc_jna_shortbyref_init(int64_t self, int32_t v) {
  int16_t *p = (int16_t *)jna_byref_alloc(self, 2);
  if (p != NULL) *p = (int16_t)v;
}
int32_t jc_jna_shortbyref_get(int64_t self) {
  return self != 0 ? *(int16_t *)jna_byref_addr(self) : 0;
}
void jc_jna_shortbyref_set(int64_t self, int32_t v) {
  if (self != 0) *(int16_t *)jna_byref_addr(self) = (int16_t)v;
}

void jc_jna_floatbyref_init(int64_t self, int64_t bits) {
  uint32_t u = (uint32_t)bits; float f = 0; memcpy(&f, &u, 4);
  float *p = (float *)jna_byref_alloc(self, 4);
  if (p != NULL) *p = f;
}
int64_t jc_jna_floatbyref_get(int64_t self) {
  float f = self != 0 ? *(float *)jna_byref_addr(self) : 0;
  uint32_t u = 0; memcpy(&u, &f, 4); return (int64_t)(uint64_t)u;
}
void jc_jna_floatbyref_set(int64_t self, int64_t bits) {
  uint32_t u = (uint32_t)bits; float f = 0; memcpy(&f, &u, 4);
  if (self != 0) *(float *)jna_byref_addr(self) = f;
}

void jc_jna_doublebyref_init(int64_t self, int64_t bits) {
  double d = 0; memcpy(&d, &bits, 8);
  double *p = (double *)jna_byref_alloc(self, 8);
  if (p != NULL) *p = d;
}
int64_t jc_jna_doublebyref_get(int64_t self) {
  double d = self != 0 ? *(double *)jna_byref_addr(self) : 0;
  int64_t bits = 0; memcpy(&bits, &d, 8); return bits;
}
void jc_jna_doublebyref_set(int64_t self, int64_t bits) {
  double d = 0; memcpy(&d, &bits, 8);
  if (self != 0) *(double *)jna_byref_addr(self) = d;
}

static int64_t jna_nativelong_new(int64_t v);
void jc_jna_nlbyref_init(int64_t self, int64_t nlObj) {
  int64_t v = nlObj != 0 ? *(int64_t *)((char *)(intptr_t)nlObj + 8) : 0;
  jc_jna_longbyref_init(self, v);
}
void jc_jna_nlbyref_set(int64_t self, int64_t nlObj) {
  int64_t v = nlObj != 0 ? *(int64_t *)((char *)(intptr_t)nlObj + 8) : 0;
  jc_jna_longbyref_set(self, v);
}
int64_t jc_jna_nlbyref_get(int64_t self) {
  return jna_nativelong_new(jc_jna_longbyref_get(self));
}

/* -------------------------------------------------------------- NativeLong */

static int64_t jna_nativelong_new(int64_t v) {
  jc_class *k = jc_class_for_name("com/sun/jna/NativeLong");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = v;
  return (int64_t)(intptr_t)o;
}
void jc_jna_nativelong_init(int64_t self, int64_t v) {
  if (self == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)self + 8) = v;
}
void jc_jna_nativelong_init_flag(int64_t self, int64_t v, int32_t flag) {
  (void)flag;
  jc_jna_nativelong_init(self, v);
}
int64_t jc_jna_nativelong_long(int64_t self) {
  if (self == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)self + 8);
}
int32_t jc_jna_nativelong_int(int64_t self) {
  return (int32_t)jc_jna_nativelong_long(self);
}
int64_t jc_jna_nativelong_toString(int64_t self) {
  char buf[64];
  snprintf(buf, sizeof buf, "%lld", (long long)jc_jna_nativelong_long(self));
  return jna_str(buf);
}
int32_t jc_jna_nativelong_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (self == 0 || other == 0) return 0;
  jc_class *k = jc_class_of(other);
  if (!jna_is_subclass(k, "com/sun/jna/NativeLong")) return 0;
  return jc_jna_nativelong_long(self) == jc_jna_nativelong_long(other) ? 1 : 0;
}
