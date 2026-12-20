/* java.lang.Package metadata and URL/jar package sealing. */
#include "jc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_package_state {
  char *name;
  jc_loader_state *owner;
  int64_t pkg_obj;
  int64_t spec_title;
  int64_t spec_version;
  int64_t spec_vendor;
  int64_t impl_title;
  int64_t impl_version;
  int64_t impl_vendor;
  char *seal_base;
  struct jc_package_state *next;
} jc_package_state;

static char *pkg_to_utf8(int64_t s) {
  if (s == 0) return NULL;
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
  out[n] = '\0';
  return out;
}

static int64_t pkg_str(const char *s) {
  return jc_string_from_utf8(s != NULL ? s : "", (int32_t)strlen(s != NULL ? s : ""));
}

static int32_t pkg_ncaseeq(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned char ca = (unsigned char)a[i];
    unsigned char cb = (unsigned char)b[i];
    if (tolower(ca) != tolower(cb)) return 0;
  }
  return 1;
}

static char *pkg_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, s, n + 1);
  return out;
}

static char *internal_to_package(const char *internal) {
  if (internal == NULL) return pkg_strdup("");
  const char *slash = strrchr(internal, '/');
  if (slash == NULL) return pkg_strdup("");
  size_t n = (size_t)(slash - internal);
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) out[i] = internal[i] == '/' ? '.' : internal[i];
  out[n] = '\0';
  return out;
}

static jc_package_state *pkg_list(jc_loader_state *st) {
  return st != NULL ? (jc_package_state *)jc_loader_aux_get(st, JC_LOADER_AUX_PACKAGES) : NULL;
}

static jc_package_state *find_pkg_state(jc_loader_state *st, const char *name) {
  for (jc_package_state *p = pkg_list(st); p != NULL; p = p->next) {
    if (strcmp(p->name, name) == 0) return p;
  }
  return NULL;
}

static jc_package_state *find_pkg(int64_t loader, const char *name) {
  jc_loader_state *st = jc_classloader_state_for(loader, 0);
  return find_pkg_state(st, name);
}

static int64_t new_package_obj(jc_package_state *p) {
  jc_class *pk = jc_class_for_name("java/lang/Package");
  if (pk == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(pk);
  *(jc_package_state **)((char *)o + 8) = p;
  p->pkg_obj = (int64_t)(intptr_t)o;
  return p->pkg_obj;
}

static jc_package_state *create_pkg(jc_loader_state *st, const char *name,
                                    int64_t spec_title, int64_t spec_version, int64_t spec_vendor,
                                    int64_t impl_title, int64_t impl_version, int64_t impl_vendor,
                                    const char *seal_base) {
  jc_package_state *p = (jc_package_state *)GC_MALLOC(sizeof(jc_package_state));
  memset(p, 0, sizeof *p);
  p->name = pkg_strdup(name);
  p->owner = st;
  p->spec_title = spec_title;
  p->spec_version = spec_version;
  p->spec_vendor = spec_vendor;
  p->impl_title = impl_title;
  p->impl_version = impl_version;
  p->impl_vendor = impl_vendor;
  p->seal_base = seal_base != NULL ? pkg_strdup(seal_base) : NULL;
  p->next = pkg_list(st);
  jc_loader_aux_set(st, JC_LOADER_AUX_PACKAGES, p);
  new_package_obj(p);
  return p;
}

static void pkg_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

int64_t jc_classloader_definePackage(int64_t loader, int64_t name, int64_t specTitle,
                                     int64_t specVersion, int64_t specVendor, int64_t implTitle,
                                     int64_t implVersion, int64_t implVendor, int64_t sealBase) {
  if (loader == 0 || name == 0) jc_throw_null();
  char *pname = pkg_to_utf8(name);
  jc_loader_state *st = jc_classloader_state_for(loader, 1);
  if (find_pkg_state(st, pname) != NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "package %s is already defined", pname);
    pkg_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  char *seal = sealBase != 0 ? pkg_to_utf8(jc_url_toString(sealBase)) : NULL;
  jc_package_state *p = create_pkg(st, pname, specTitle, specVersion, specVendor,
                                   implTitle, implVersion, implVendor, seal);
  return p->pkg_obj;
}

int64_t jc_classloader_getDefinedPackage(int64_t loader, int64_t name) {
  if (loader == 0 || name == 0) jc_throw_null();
  jc_package_state *p = find_pkg(loader, pkg_to_utf8(name));
  return p != NULL ? p->pkg_obj : 0;
}

int64_t jc_classloader_getDefinedPackages(int64_t loader) {
  jc_class *pk = jc_class_for_name("java/lang/Package");
  if (pk == NULL) return 0;
  jc_loader_state *st = jc_classloader_state_for(loader, 0);
  int32_t count = 0;
  for (jc_package_state *p = pkg_list(st); p != NULL; p = p->next) count++;
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Package;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  int32_t i = 0;
  for (jc_package_state *p = pkg_list(st); p != NULL; p = p->next) {
    ((int64_t *)a->data)[i++] = p->pkg_obj;
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_class_getPackage(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  char *pname = internal_to_package(k->name);
  int64_t loader = jc_class_get_classloader(cls);
  if (loader == 0) loader = jc_classloader_getSystem();
  jc_loader_state *st = jc_classloader_state_for(loader, 1);
  jc_package_state *p = find_pkg_state(st, pname);
  if (p == NULL) p = create_pkg(st, pname, 0, 0, 0, 0, 0, 0, NULL);
  return p->pkg_obj;
}

int64_t jc_class_getPackageName(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  return pkg_str(internal_to_package(k->name));
}

void jc_package_check_define(int64_t loader, const char *internal_name,
                             const char *source_url, int32_t manifest_sealed) {
  if (loader == 0) return;
  char *pname = internal_to_package(internal_name);
  jc_loader_state *st = jc_classloader_state_for(loader, 1);
  jc_package_state *p = find_pkg_state(st, pname);
  if (p == NULL) {
    p = create_pkg(st, pname, 0, 0, 0, 0, 0, 0, manifest_sealed ? source_url : NULL);
    return;
  }
  if (manifest_sealed && p->seal_base == NULL && source_url != NULL) {
    p->seal_base = pkg_strdup(source_url);
  }
  if (p->seal_base != NULL && source_url != NULL && strcmp(p->seal_base, source_url) != 0) {
    char msg[1024];
    snprintf(msg, sizeof msg, "sealing violation: package %s is sealed", pname);
    pkg_throw("java/lang/SecurityException", msg);
  }
}

static jc_package_state *pkg_state_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(jc_package_state **)((char *)(intptr_t)obj + 8);
}

int64_t jc_package_getName(int64_t obj) { return pkg_str(pkg_state_of(obj)->name); }
int64_t jc_package_getSpecificationTitle(int64_t obj) { return pkg_state_of(obj)->spec_title; }
int64_t jc_package_getSpecificationVersion(int64_t obj) { return pkg_state_of(obj)->spec_version; }
int64_t jc_package_getSpecificationVendor(int64_t obj) { return pkg_state_of(obj)->spec_vendor; }
int64_t jc_package_getImplementationTitle(int64_t obj) { return pkg_state_of(obj)->impl_title; }
int64_t jc_package_getImplementationVersion(int64_t obj) { return pkg_state_of(obj)->impl_version; }
int64_t jc_package_getImplementationVendor(int64_t obj) { return pkg_state_of(obj)->impl_vendor; }
int32_t jc_package_isSealed(int64_t obj) { return pkg_state_of(obj)->seal_base != NULL ? 1 : 0; }
int32_t jc_package_isSealed_url(int64_t obj, int64_t url) {
  jc_package_state *p = pkg_state_of(obj);
  if (p->seal_base == NULL || url == 0) return 0;
  char *u = pkg_to_utf8(jc_url_toString(url));
  return strcmp(p->seal_base, u) == 0 ? 1 : 0;
}

int32_t jc_package_hashCode(int64_t obj) {
  const char *n = pkg_state_of(obj)->name;
  int32_t h = 0;
  for (; *n; n++) h = h * 31 + (unsigned char)*n;
  return h;
}

int32_t jc_package_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_package_state *pa = pkg_state_of(a);
  jc_package_state *pb = pkg_state_of(b);
  return pa->owner == pb->owner && strcmp(pa->name, pb->name) == 0;
}

int64_t jc_package_toString(int64_t obj) {
  jc_package_state *p = pkg_state_of(obj);
  size_t n = strlen(p->name) + 9;
  char *buf = (char *)GC_MALLOC(n);
  snprintf(buf, n, "package %s", p->name);
  return pkg_str(buf);
}

/* Parse a jar manifest to decide whether a package is sealed by the manifest.
 * Per-package entry attributes override the main section (JAR specification). */
int32_t jc_jar_manifest_sealed(int64_t pathStr, const char *internal_name) {
  if (pathStr == 0 || internal_name == NULL) return 0;
  const char *slash = strrchr(internal_name, '/');
  if (slash == NULL) return 0;
  size_t pn = (size_t)(slash - internal_name) + 1;
  char *pkg_path = (char *)GC_MALLOC(pn + 1);
  memcpy(pkg_path, internal_name, pn);
  pkg_path[pn] = '\0';
  int64_t entry = pkg_str("META-INF/MANIFEST.MF");
  int64_t bytes = jc_zip_read_entry_bytes(pathStr, entry);
  if (bytes == 0) return 0;
  jc_array *arr = (jc_array *)(intptr_t)bytes;
  int32_t len = arr->length;
  char *buf = (char *)GC_MALLOC((size_t)len + 1);
  memcpy(buf, arr->data, (size_t)len);
  buf[len] = '\0';

  int32_t main_sealed = 0, main_done = 0;
  int32_t pkg_sealed = 0, pkg_found = 0;
  int32_t in_main = 1;
  char *cur_name = NULL;
  char *cur_sealed = NULL;
  size_t pos = 0;
  while (pos < (size_t)len) {
    size_t start = pos;
    while (pos < (size_t)len && buf[pos] != '\n') pos++;
    size_t end = pos;
    if (pos < (size_t)len && buf[pos] == '\n') pos++;
    if (end > start && buf[end - 1] == '\r') end--;
    if (end == start) {
      if (in_main) {
        if (main_done == 0) {
          main_done = 1;
          in_main = 0;
        }
      } else if (cur_name != NULL) {
        if (pkg_found == 0 && strcmp(cur_name, pkg_path) == 0 && cur_sealed != NULL) {
          pkg_found = 1;
          pkg_sealed = (tolower((unsigned char)cur_sealed[0]) == 't');
        }
        cur_name = NULL;
        cur_sealed = NULL;
      }
      continue;
    }
    char *colon = memchr(buf + start, ':', end - start);
    if (colon == NULL) continue;
    size_t klen = (size_t)(colon - (buf + start));
    size_t vstart = (size_t)(colon - buf) + 1;
    while (vstart < end && (buf[vstart] == ' ' || buf[vstart] == '\t')) vstart++;
    size_t vlen = end - vstart;
    if (in_main && main_done == 0) {
      if (klen == 6 && pkg_ncaseeq(buf + start, "Sealed", 6) && vlen >= 1)
        main_sealed = (tolower((unsigned char)buf[vstart]) == 't');
    } else if (!in_main) {
      if (klen == 4 && pkg_ncaseeq(buf + start, "Name", 4)) {
        cur_name = (char *)GC_MALLOC(vlen + 1);
        memcpy(cur_name, buf + vstart, vlen);
        cur_name[vlen] = '\0';
      } else if (klen == 6 && pkg_ncaseeq(buf + start, "Sealed", 6) && vlen >= 1) {
        cur_sealed = (char *)GC_MALLOC(vlen + 1);
        memcpy(cur_sealed, buf + vstart, vlen);
        cur_sealed[vlen] = '\0';
      }
    }
  }
  if (!in_main && cur_name != NULL && pkg_found == 0 && strcmp(cur_name, pkg_path) == 0 &&
      cur_sealed != NULL) {
    pkg_found = 1;
    pkg_sealed = (tolower((unsigned char)cur_sealed[0]) == 't');
  }
  return pkg_found ? pkg_sealed : main_sealed;
}
