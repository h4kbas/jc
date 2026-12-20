/* Dynamic JDK proxies over the compiled world. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_proxy_method {
  jc_class *iface;
  const char *name;
  const char *desc;
  int32_t access;
  int32_t pcount;
  jc_class *const *exceptions;
  int32_t exception_count;
  int32_t _pad;
} jc_proxy_method;

typedef struct jc_proxy_iface {
  jc_class *iface;
  const int32_t *indices;
  int32_t count;
  int32_t _pad;
  const int32_t *resolved;
} jc_proxy_iface;

typedef struct jc_proxy_impl {
  const char *name;
  const char *desc;
  void *fn;
} jc_proxy_impl;

static const jc_proxy_method *g_methods;
static int32_t g_method_count;
static const jc_proxy_iface *g_ifaces;
static int32_t g_iface_count;
static const jc_proxy_impl *g_impls;
static int32_t g_impl_count;

void jc_register_proxy_methods(const jc_proxy_method *methods, int32_t count) {
  g_methods = methods;
  g_method_count = count;
}

void jc_register_proxy_interfaces(const jc_proxy_iface *ifaces, int32_t count) {
  g_ifaces = ifaces;
  g_iface_count = count;
}

void jc_register_proxy_impls(const jc_proxy_impl *impls, int32_t count) {
  g_impls = impls;
  g_impl_count = count;
}

typedef struct jc_proxy_class {
  jc_class *klass;
  int64_t loader;
  int32_t direct_count;
  jc_class **direct;
  int32_t all_count;
  jc_class **all;
  int32_t method_count;
  int32_t *method_entries; /* implementation descriptor indices into g_methods */
  int32_t *method_resolved; /* Method metadata indices into g_methods */
  jc_class **method_owners; /* actual declaring class pointer for this loader */
  jc_class ***method_excs; /* per-method declared exception lists */
  int32_t *method_exc_counts;
  void **method_fns;
  int64_t *method_objs; /* cached Method objects handed to handlers */
  int64_t constructor_obj;
  struct jc_proxy_class *next;
} jc_proxy_class;

static jc_proxy_class *g_proxy_classes;
static jc_proxy_class *g_universal_proxy;
static long long g_proxy_seq;

static void proxy_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static char *proxy_to_utf8(int64_t s) {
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

static int32_t desc_char_index(char c) {
  switch (c) {
    case 'Z': return 1;
    case 'B': return 2;
    case 'C': return 3;
    case 'S': return 4;
    case 'I': return 5;
    case 'J': return 6;
    case 'F': return 7;
    case 'D': return 8;
    default: return 0;
  }
}

static jc_class *box_class_for_kind(int32_t kind) {
  switch (kind) {
    case 1: return jc_class_for_name("java/lang/Boolean");
    case 2: return jc_class_for_name("java/lang/Byte");
    case 3: return jc_class_for_name("java/lang/Character");
    case 4: return jc_class_for_name("java/lang/Short");
    case 5: return jc_class_for_name("java/lang/Integer");
    case 6: return jc_class_for_name("java/lang/Long");
    case 7: return jc_class_for_name("java/lang/Float");
    case 8: return jc_class_for_name("java/lang/Double");
  }
  return NULL;
}

static jc_class *class_for_desc(const char *d) {
  if (d == NULL || *d == 0) return NULL;
  if (*d == '[') return jc_class_for_name(d);
  if (*d == 'L') {
    char buf[512];
    size_t n = 0;
    d++;
    while (*d != 0 && *d != ';' && n + 1 < sizeof buf) buf[n++] = *d++;
    buf[n] = 0;
    return jc_class_for_name(buf);
  }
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

static int32_t same_class(jc_class *a, jc_class *b) {
  if (a == b) return 1;
  if (a == NULL || b == NULL) return 0;
  jc_class *ca = jc_class_canonical(a);
  jc_class *cb = jc_class_canonical(b);
  if (ca == cb) return 1;
  return a->name != NULL && b->name != NULL && strcmp(a->name, b->name) == 0;
}

static jc_proxy_class *find_info(jc_class *k) {
  if (k == NULL) return NULL;
  for (jc_proxy_class *pi = g_proxy_classes; pi != NULL; pi = pi->next) {
    if (pi->klass == k) return pi;
  }
  if (g_universal_proxy != NULL && g_universal_proxy->klass == k)
    return g_universal_proxy;
  return NULL;
}

static const jc_proxy_impl *find_impl(const char *name, const char *desc) {
  for (int32_t i = 0; i < g_impl_count; i++) {
    if (strcmp(g_impls[i].name, name) == 0 && strcmp(g_impls[i].desc, desc) == 0)
      return &g_impls[i];
  }
  return NULL;
}

void *jc_proxy_impl_fn(const char *name, const char *desc) {
  const jc_proxy_impl *im = find_impl(name, desc);
  return im != NULL ? im->fn : NULL;
}

static const jc_proxy_iface *find_iface_entry(jc_class *iface) {
  if (iface == NULL) return NULL;
  jc_class *canon = jc_class_canonical(iface);
  for (int32_t i = 0; i < g_iface_count; i++) {
    jc_class *e = g_ifaces[i].iface;
    if (e == canon || e == iface) return &g_ifaces[i];
    if (e != NULL && e->name != NULL && iface->name != NULL &&
        strcmp(e->name, iface->name) == 0) return &g_ifaces[i];
  }
  return NULL;
}

/* Find the selected metadata entry for an interface method declaration. */
static int32_t find_method_decl(jc_class *owner, const char *name, const char *desc) {
  jc_class *canon = jc_class_canonical(owner);
  for (int32_t i = 0; i < g_method_count; i++) {
    const jc_proxy_method *m = &g_methods[i];
    if (strcmp(m->name, name) != 0 || strcmp(m->desc, desc) != 0) continue;
    if (same_class(m->iface, canon)) return i;
  }
  return -1;
}

static void short_signature(const char *desc, char *out, size_t cap) {
  const char *p = strchr(desc, ')');
  size_t n = p != NULL ? (size_t)(p - desc + 1) : strlen(desc);
  if (n >= cap) n = cap - 1;
  memcpy(out, desc, n);
  out[n] = 0;
}

static int32_t has_primitive_return(const char *desc) {
  const char *p = strchr(desc, ')');
  if (p == NULL) return 0;
  p++;
  return desc_char_index(*p) != 0 || *p == 'V';
}

static const char *return_desc(const char *desc) {
  const char *p = strchr(desc, ')');
  return p != NULL ? p + 1 : desc;
}

static jc_class *resolve_variant_iface(jc_proxy_class *pi, jc_class *decl) {
  if (decl == NULL) return NULL;
  jc_class *canon = jc_class_canonical(decl);
  if (strcmp(canon->name, "java/lang/Object") == 0) return canon;
  for (int32_t i = 0; i < pi->all_count; i++) {
    jc_class *c = pi->all[i];
    if (c == canon || same_class(c, canon)) return c;
  }
  return canon;
}

static void add_elem(jc_class ***arr, int32_t *count, int32_t *cap, jc_class *k) {
  if (k == NULL) return;
  for (int32_t i = 0; i < *count; i++) {
    if ((*arr)[i] == k) return;
  }
  if (*count == *cap) {
    int32_t nc = *cap ? *cap * 2 : 8;
    jc_class **na = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)nc);
    if (*count > 0) memcpy(na, *arr, sizeof(jc_class *) * (size_t)*count);
    *arr = na;
    *cap = nc;
  }
  (*arr)[(*count)++] = k;
}

static void collect_transitive(jc_class *k, jc_class ***arr, int32_t *count, int32_t *cap) {
  if (k == NULL) return;
  int before = *count;
  add_elem(arr, count, cap, k);
  if (*count == before) return;
  for (int32_t i = 0; i < k->iface_count; i++) {
    if (k->ifaces != NULL && k->ifaces[i].iface != NULL)
      collect_transitive(k->ifaces[i].iface, arr, count, cap);
  }
  if (k->iface_count == 0 && k->interfaces != NULL) {
    for (int32_t i = 0; i < k->interfaces_count; i++)
      collect_transitive((jc_class *)k->interfaces[i], arr, count, cap);
  }
}

static const char *package_of(const jc_class *k) {
  if (k == NULL || k->name == NULL) return "";
  const char *slash = strrchr(k->name, '/');
  if (slash == NULL) return "";
  size_t n = (size_t)(slash - k->name);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, k->name, n);
  out[n] = 0;
  return out;
}

static const char *package_key(const jc_class *k, size_t *len) {
  const char *name = k->name != NULL ? k->name : "";
  const char *slash = strrchr(name, '/');
  *len = slash == NULL ? 0 : (size_t)(slash - name);
  return name;
}

static void validate_proxy_ifaces(int64_t loader, jc_class **ifaces, int32_t count) {
  if (count > 65535) {
    char msg[64];
    snprintf(msg, sizeof msg, "interface limit exceeded: %d", count);
    proxy_throw("java/lang/IllegalArgumentException", msg);
  }
  const char *nonpub_pkg = NULL;
  size_t nonpub_pkg_len = 0;
  for (int32_t i = 0; i < count; i++) {
    jc_class *intf = ifaces[i];
    if (intf == NULL) proxy_throw("java/lang/NullPointerException", NULL);
    if ((intf->access_flags & 0x0200) == 0) {
      char msg[600];
      char *name = (char *)GC_MALLOC(strlen(intf->name) + 1);
      size_t n = strlen(intf->name);
      for (size_t j = 0; j < n; j++) name[j] = intf->name[j] == '/' ? '.' : intf->name[j];
      name[n] = 0;
      snprintf(msg, sizeof msg, "%s is not an interface", name);
      proxy_throw("java/lang/IllegalArgumentException", msg);
    }
    if ((intf->flags & 1) != 0) {
      char msg[600];
      snprintf(msg, sizeof msg, "%s is a sealed interface", intf->name);
      proxy_throw("java/lang/IllegalArgumentException", msg);
    }
    for (int32_t j = 0; j < i; j++) {
      if (ifaces[j] == intf) {
        char msg[600];
        snprintf(msg, sizeof msg, "repeated interface: %s", intf->name);
        proxy_throw("java/lang/IllegalArgumentException", msg);
      }
    }
    if ((intf->access_flags & 0x0001) == 0) {
      size_t plen = 0;
      const char *pk = package_key(intf, &plen);
      if (nonpub_pkg == NULL) {
        nonpub_pkg = pk;
        nonpub_pkg_len = plen;
      } else if (plen != nonpub_pkg_len || memcmp(pk, nonpub_pkg, plen) != 0) {
        proxy_throw("java/lang/IllegalArgumentException",
                    "cannot have non-public interfaces in different packages");
      }
      if (jc_class_get_classloader((int64_t)(intptr_t)intf) != loader) {
        proxy_throw("java/lang/IllegalArgumentException",
                    "non-public interface is not defined by the given loader");
      }
    }
    if (!jc_classloader_visible(loader, intf)) {
      char msg[700];
      snprintf(msg, sizeof msg, "%s is not visible from class loader", intf->name);
      proxy_throw("java/lang/IllegalArgumentException", msg);
    }
  }
}

static int32_t proxy_exc_contains(jc_class **list, int32_t n, jc_class *k) {
  for (int32_t i = 0; i < n; i++) {
    if (list[i] == k || same_class(list[i], k)) return 1;
  }
  return 0;
}

static int32_t proxy_exc_assignable(jc_class *sup, jc_class *sub) {
  if (sup == NULL || sub == NULL) return 0;
  if (sup == sub || same_class(sup, sub)) return 1;
  return jc_class_isAssignableFrom(sup, sub);
}

/* JDK addProxyMethod reduces duplicate declarations with the same return
 * type to the greatest compatible set of declared exceptions. */
static void proxy_exc_merge(jc_class ***dst, int32_t *dst_count,
                            jc_class *const *src, int32_t src_count) {
  if (src == NULL || src_count <= 0) return;
  jc_class **a = *dst;
  int32_t na = *dst_count;
  if (a == NULL || na == 0) {
    jc_class **out = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)src_count);
    int32_t n = 0;
    for (int32_t i = 0; i < src_count; i++) {
      if (src[i] != NULL && !proxy_exc_contains(out, n, src[i])) out[n++] = src[i];
    }
    *dst = out;
    *dst_count = n;
    return;
  }
  jc_class **out = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(na + src_count));
  int32_t n = 0;
  for (int32_t i = 0; i < na; i++) {
    int32_t keep = 0;
    for (int32_t j = 0; j < src_count; j++) {
      if (proxy_exc_assignable(src[j], a[i])) { keep = 1; break; }
    }
    if (keep && !proxy_exc_contains(out, n, a[i])) out[n++] = a[i];
  }
  for (int32_t j = 0; j < src_count; j++) {
    int32_t keep = 0;
    for (int32_t i = 0; i < na; i++) {
      if (proxy_exc_assignable(a[i], src[j])) { keep = 1; break; }
    }
    if (keep && src[j] != NULL && !proxy_exc_contains(out, n, src[j])) out[n++] = src[j];
  }
  *dst = out;
  *dst_count = n;
}

static void check_return_types(jc_class **ifaces, int32_t count) {
  /* Group effective methods by short signature and verify covariant types. */
  typedef struct sig_group {
    char *sig;
    const char **returns;
    int32_t nreturns;
    int32_t cap;
    const char *name;
  } sig_group;
  sig_group *groups = NULL;
  int32_t ngroups = 0, gcap = 0;
  for (int32_t i = 0; i < count; i++) {
    const jc_proxy_iface *tab = find_iface_entry(ifaces[i]);
    if (tab == NULL) continue;
    for (int32_t j = 0; j < tab->count; j++) {
      int32_t di = tab->indices[j];
      if (di < 0 || di >= g_method_count) continue;
      const jc_proxy_method *m = &g_methods[di];
      if (strcmp(m->name, "<init>") == 0) continue;
      char sig[512];
      short_signature(m->desc, sig, sizeof sig);
      char keybuf[600];
      snprintf(keybuf, sizeof keybuf, "%s%s", m->name, sig);
      sig_group *g = NULL;
      for (int32_t k = 0; k < ngroups; k++) {
        if (strcmp(groups[k].sig, keybuf) == 0) { g = &groups[k]; break; }
      }
      if (g == NULL) {
        if (ngroups == gcap) {
          int32_t nc = gcap ? gcap * 2 : 8;
          sig_group *ng = (sig_group *)GC_MALLOC(sizeof(sig_group) * (size_t)nc);
          if (ngroups > 0) memcpy(ng, groups, sizeof(sig_group) * (size_t)ngroups);
          groups = ng;
          gcap = nc;
        }
        g = &groups[ngroups++];
        memset(g, 0, sizeof *g);
        g->sig = (char *)GC_MALLOC(strlen(keybuf) + 1);
        strcpy(g->sig, keybuf);
        g->name = m->name;
      }
      const char *rd = return_desc(m->desc);
      int dup = 0;
      for (int32_t k = 0; k < g->nreturns; k++) {
        if (strcmp(g->returns[k], rd) == 0) { dup = 1; break; }
      }
      if (!dup) {
        if (g->nreturns == g->cap) {
          int32_t nc = g->cap ? g->cap * 2 : 4;
          const char **nr = (const char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
          if (g->nreturns > 0) memcpy(nr, g->returns, sizeof(char *) * (size_t)g->nreturns);
          g->returns = nr;
          g->cap = nc;
        }
        g->returns[g->nreturns++] = rd;
      }
    }
  }
  for (int32_t i = 0; i < ngroups; i++) {
    sig_group *g = &groups[i];
    if (g->nreturns < 2) continue;
    for (int32_t r = 0; r < g->nreturns; r++) {
      if (has_primitive_return(g->returns[r]) || g->returns[r][0] == 'V') {
        char msg[700];
        snprintf(msg, sizeof msg,
                 "methods with same signature %s but incompatible return types: %s and others",
                 g->sig, g->returns[r]);
        proxy_throw("java/lang/IllegalArgumentException", msg);
      }
    }
    int32_t ok = 0;
    for (int32_t r = 0; r < g->nreturns && !ok; r++) {
      jc_class *rc = class_for_desc(g->returns[r]);
      if (rc == NULL) continue;
      int32_t all = 1;
      for (int32_t o = 0; o < g->nreturns; o++) {
        if (o == r) continue;
        jc_class *oc = class_for_desc(g->returns[o]);
        if (oc == NULL || !jc_class_isAssignableFrom(oc, rc)) { all = 0; break; }
      }
      if (all) ok = 1;
    }
    if (!ok) {
      char msg[700];
      snprintf(msg, sizeof msg,
               "methods with same signature %s but incompatible return types", g->sig);
      proxy_throw("java/lang/IllegalArgumentException", msg);
    }
  }
}

static jc_proxy_class *create_variant(int64_t loader, jc_class **ifaces, int32_t count,
                                      int32_t validate) {
  if (validate) {
    validate_proxy_ifaces(loader, ifaces, count);
    check_return_types(ifaces, count);
  }
  /* Cache by loader and exact ordered interface list. */
  if (validate) {
    for (jc_proxy_class *pi = g_proxy_classes; pi != NULL; pi = pi->next) {
      if (pi->loader != loader || pi->direct_count != count) continue;
      int32_t same = 1;
      for (int32_t i = 0; i < count; i++) {
        if (pi->direct[i] != ifaces[i]) { same = 0; break; }
      }
      if (same) return pi;
    }
  }

  jc_class *template = jc_class_for_name("jc/Proxy");
  if (template == NULL) {
    proxy_throw("java/lang/UnsupportedOperationException", "proxy support is not compiled in");
    return NULL;
  }

  jc_proxy_class *pi = (jc_proxy_class *)GC_MALLOC(sizeof(jc_proxy_class));
  memset(pi, 0, sizeof *pi);
  pi->loader = loader;
  pi->direct_count = count;
  pi->direct = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(count > 0 ? count : 1));
  for (int32_t i = 0; i < count; i++) pi->direct[i] = ifaces[i];

  int32_t all_cap = 0;
  for (int32_t i = 0; i < count; i++)
    collect_transitive(ifaces[i], &pi->all, &pi->all_count, &all_cap);
  /* Include direct interfaces first for owner resolution. */

  /* Select proxy methods in JDK order: Object methods first, then each
   * method of each requested interface. Duplicate short signatures keep one
   * entry per return type like JDK ProxyGenerator, while the winning entry
   * records the Method metadata returned by fromClass.getMethod(name, params). */
  int32_t maxentries = 3;
  for (int32_t i = 0; i < count; i++) {
    const jc_proxy_iface *tab = find_iface_entry(ifaces[i]);
    if (tab != NULL) maxentries += tab->count;
  }
  if (maxentries < 3) maxentries = 3;
  int32_t *entries = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)maxentries);
  int32_t *resolved = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)maxentries);
  jc_class ***excs = (jc_class ***)GC_MALLOC(sizeof(jc_class **) * (size_t)maxentries);
  int32_t *exccounts = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)maxentries);
  int32_t nentries = 0;
  for (int32_t i = 0; i < 3 && i < g_method_count; i++) {
    entries[nentries] = i;
    resolved[nentries] = i;
    excs[nentries] = NULL;
    exccounts[nentries] = 0;
    nentries++;
  }
  for (int32_t i = 0; i < count; i++) {
    const jc_proxy_iface *tab = find_iface_entry(ifaces[i]);
    if (tab == NULL) continue;
    for (int32_t j = 0; j < tab->count; j++) {
      int32_t di = tab->indices[j];
      if (di < 0 || di >= g_method_count) continue;
      int32_t rdi = tab->resolved != NULL ? tab->resolved[j] : di;
      if (rdi < 0 || rdi >= g_method_count) rdi = di;
      const jc_proxy_method *m = &g_methods[di];
      int32_t existing = -1;
      for (int32_t k = 0; k < nentries; k++) {
        const jc_proxy_method *em = &g_methods[entries[k]];
        if (strcmp(em->name, m->name) == 0 && strcmp(em->desc, m->desc) == 0) {
          existing = k;
          break;
        }
      }
      if (existing >= 0) {
        proxy_exc_merge(&excs[existing], &exccounts[existing],
                        m->exceptions, m->exception_count);
        continue;
      }
      entries[nentries] = di;
      resolved[nentries] = rdi;
      excs[nentries] = NULL;
      exccounts[nentries] = 0;
      proxy_exc_merge(&excs[nentries], &exccounts[nentries],
                      m->exceptions, m->exception_count);
      nentries++;
    }
  }
  pi->method_count = nentries;
  pi->method_entries = entries;
  pi->method_resolved = resolved;
  pi->method_owners = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(nentries > 0 ? nentries : 1));
  pi->method_excs = excs;
  pi->method_exc_counts = exccounts;
  pi->method_fns = (void **)GC_MALLOC(sizeof(void *) * (size_t)(nentries > 0 ? nentries : 1));
  pi->method_objs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(nentries > 0 ? nentries : 1));
  for (int32_t i = 0; i < nentries; i++) {
    const jc_proxy_method *m = &g_methods[entries[i]];
    int32_t rdi = pi->method_resolved[i];
    if (rdi < 0 || rdi >= g_method_count) rdi = entries[i];
    const jc_proxy_method *rm = &g_methods[rdi];
    pi->method_owners[i] = resolve_variant_iface(pi, rm->iface);
    const jc_proxy_impl *im = find_impl(m->name, m->desc);
    pi->method_fns[i] = im != NULL ? im->fn : NULL;
  }

  /* Determine package/access and unique class name. */
  const char *pkg = NULL;
  size_t pkg_len = 0;
  int32_t all_public = 1;
  for (int32_t i = 0; i < count; i++) {
    if ((ifaces[i]->access_flags & 0x0001) == 0) {
      all_public = 0;
      if (pkg == NULL) {
        pkg = package_key(ifaces[i], &pkg_len);
      }
    }
  }
  char namebuf[700];
  long long seq = g_proxy_seq++;
  if (!all_public && pkg != NULL && pkg_len > 0) {
    snprintf(namebuf, sizeof namebuf, "%.*s/$Proxy%lld", (int)pkg_len, pkg, seq);
  } else if (!all_public) {
    snprintf(namebuf, sizeof namebuf, "$Proxy%lld", seq);
  } else {
    snprintf(namebuf, sizeof namebuf, "jdk/proxy1/$Proxy%lld", seq);
  }
  char *clsname = (char *)GC_MALLOC(strlen(namebuf) + 1);
  strcpy(clsname, namebuf);

  jc_class *k = (jc_class *)GC_MALLOC(sizeof(jc_class));
  *k = *template;
  k->meta = NULL;
  k->name = clsname;
  k->super = template->super;
  k->kind = 0;
  k->size = 16;
  k->vtable_len = template->vtable_len;
  k->vtable = template->vtable;
  k->flags = 0;
  k->component = NULL;
  k->finalizer = NULL;
  k->permitted = NULL;
  k->permitted_count = 0;
  k->init = NULL;
  k->fill_in_stack_trace = NULL;
  k->class_hash = 0;
  k->access_flags = (all_public ? 0x0001 : 0) | 0x0010;
  k->has_inner = 0;
  k->has_enclosing_method = 0;
  k->inner_name = NULL;
  k->outer_class = NULL;
  k->enclosing_class = NULL;
  k->enclosing_method = NULL;
  k->enclosing_desc = NULL;
  k->nest_host = NULL;
  k->nest_members = NULL;
  k->nest_members_count = 0;
  k->declared_classes = NULL;
  k->declared_classes_count = 0;
  k->record_components = NULL;
  k->record_components_count = 0;
  k->has_record = 0;

  const jc_class **direct_arr = (const jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(count > 0 ? count : 1));
  for (int32_t i = 0; i < count; i++) direct_arr[i] = pi->direct[i];
  k->interfaces = direct_arr;
  k->interfaces_count = count;

  /* Build the transitive interface maps with shared template method tables. */
  jc_class *tmpl_super = template;
  k->iface_count = pi->all_count;
  if (pi->all_count > 0) {
    jc_iface_map *maps = (jc_iface_map *)GC_MALLOC(sizeof(jc_iface_map) * (size_t)pi->all_count);
    for (int32_t i = 0; i < pi->all_count; i++) {
      jc_class *ifc = pi->all[i];
      maps[i].iface = ifc;
      maps[i].count = 0;
      maps[i]._pad = 0;
      maps[i].methods = NULL;
      for (int32_t t = 0; t < tmpl_super->iface_count; t++) {
        jc_iface_map *tm = &tmpl_super->ifaces[t];
        if (tm->iface == ifc || same_class(tm->iface, ifc)) {
          maps[i].count = tm->count;
          maps[i].methods = tm->methods;
          break;
        }
      }
      if (maps[i].methods == NULL) {
        /* Fallback: expose every proxy implementation for this interface so
         * calls still route to the handler. */
        const jc_proxy_iface *tab = find_iface_entry(ifc);
        if (tab != NULL && tab->count > 0) {
          jc_iface_method *ms = (jc_iface_method *)GC_MALLOC(sizeof(jc_iface_method) * (size_t)tab->count);
          int32_t mc = 0;
          for (int32_t j = 0; j < tab->count; j++) {
            int32_t di = tab->indices[j];
            if (di < 0 || di >= g_method_count) continue;
            const jc_proxy_method *m = &g_methods[di];
            const jc_proxy_impl *im = find_impl(m->name, m->desc);
            if (im == NULL) continue;
            ms[mc].name = m->name;
            ms[mc].desc = m->desc;
            ms[mc].fn = im->fn;
            mc++;
          }
          maps[i].count = mc;
          maps[i].methods = ms;
        }
      }
    }
    k->ifaces = maps;
  } else {
    k->ifaces = NULL;
  }

  pi->klass = k;
  jc_class_set_effective_loader(k, loader);
  if (validate) {
    pi->next = g_proxy_classes;
    g_proxy_classes = pi;
  } else {
    pi->next = NULL;
    if (g_universal_proxy == NULL) g_universal_proxy = pi;
  }
  return pi;
}

int64_t jc_proxy_get_proxy_class(int64_t loader, int64_t ifaces) {
  if (ifaces == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)ifaces;
  int32_t count = a->length;
  jc_class **list = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(count > 0 ? count : 1));
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < count; i++) {
    if (slots[i] == 0) proxy_throw("java/lang/NullPointerException", NULL);
    list[i] = (jc_class *)(intptr_t)slots[i];
  }
  jc_proxy_class *pi = create_variant(loader, list, count, 1);
  return pi != NULL ? (int64_t)(intptr_t)pi->klass : 0;
}

int64_t jc_proxy_new_instance(int64_t loader, int64_t ifaces, int64_t handler) {
  if (handler == 0) jc_throw_null();
  int64_t cls = jc_proxy_get_proxy_class(loader, ifaces);
  if (cls == 0) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = handler;
  return (int64_t)(intptr_t)o;
}

int64_t jc_proxy_new(int64_t handler) {
  if (handler == 0) jc_throw_null();
  if (g_universal_proxy == NULL) {
    int32_t n = g_iface_count;
    jc_class **list = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(n > 0 ? n : 1));
    int32_t m = 0;
    for (int32_t i = 0; i < n; i++) {
      jc_class *ifc = g_ifaces[i].iface;
      int dup = 0;
      for (int32_t j = 0; j < m; j++) if (list[j] == ifc) { dup = 1; break; }
      if (!dup) list[m++] = ifc;
    }
    create_variant(jc_classloader_system_loader(), list, m, 0);
  }
  jc_class *k = g_universal_proxy != NULL ? g_universal_proxy->klass : jc_class_for_name("jc/Proxy");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = handler;
  return (int64_t)(intptr_t)o;
}

int64_t jc_proxy_get_handler(int64_t proxy) {
  if (proxy == 0) jc_throw_null();
  jc_class *k = jc_class_of(proxy);
  if (find_info(k) == NULL) {
    proxy_throw("java/lang/IllegalArgumentException", "not a proxy instance");
    return 0;
  }
  return *(int64_t *)((char *)(intptr_t)proxy + 8);
}

int32_t jc_proxy_class_is_proxy_ptr(jc_class *k) {
  return find_info(k) != NULL;
}

int32_t jc_proxy_is_proxy(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return find_info((jc_class *)(intptr_t)cls) != NULL;
}

int32_t jc_proxy_class_is_proxy_super(jc_class *k) {
  jc_class *p = jc_class_for_name("java/lang/reflect/Proxy");
  return k != NULL && p != NULL && k->super == p;
}

/* jc_proxy_method_describe exposes a proxied method's name and descriptor to
 * runtime interface handlers such as JNA's Native.load adapter. */
int32_t jc_proxy_method_describe(int64_t methodObj, const char **name, const char **desc) {
  if (methodObj == 0) return 0;
  jc_object *o = (jc_object *)(intptr_t)methodObj;
  jc_member *m = (jc_member *)(intptr_t)*(int64_t *)((char *)o + 8);
  if (m == NULL || m->name == NULL || m->desc == NULL) return 0;
  if (name != NULL) *name = m->name;
  if (desc != NULL) *desc = m->desc;
  return 1;
}

static int64_t make_member_object(const char *cls_name, jc_member *m) {
  jc_class *k = jc_class_for_name(cls_name);
  if (k == NULL) {
    proxy_throw("java/lang/UnsupportedOperationException", "reflection metadata is not compiled in");
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_member **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

static jc_member *new_member(void) {
  jc_member *m = (jc_member *)GC_MALLOC(sizeof(jc_member));
  memset(m, 0, sizeof *m);
  return m;
}

int64_t jc_proxy_method_at(int32_t index) {
  if (index < 0 || index >= g_method_count) jc_throw_null();
  const jc_proxy_method *pm = &g_methods[index];
  jc_member *m = new_member();
  m->kind = 0;
  m->access = pm->access;
  m->pcount = pm->pcount;
  m->cls = pm->iface;
  m->name = pm->name;
  m->desc = pm->desc;
  m->fn = NULL;
  m->exceptions = pm->exceptions;
  m->exception_count = pm->exception_count;
  return make_member_object("java/lang/reflect/Method", m);
}

static int32_t find_proxy_entry(jc_proxy_class *pi, const char *name, const char *desc) {
  if (pi == NULL || name == NULL || desc == NULL) return -1;
  for (int32_t i = 0; i < pi->method_count; i++) {
    int32_t di = pi->method_entries[i];
    if (di < 0 || di >= g_method_count) continue;
    const jc_proxy_method *pm = &g_methods[di];
    if (strcmp(pm->name, name) == 0 && strcmp(pm->desc, desc) == 0) return i;
  }
  return -1;
}

int64_t jc_proxy_method_for(int64_t proxy, const char *name, const char *desc) {
  if (proxy == 0) jc_throw_null();
  if (name == NULL || desc == NULL) return 0;
  jc_class *k = jc_class_of(proxy);
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL) return jc_proxy_method_at(-1);
  int32_t i = find_proxy_entry(pi, name, desc);
  if (i < 0) {
    jc_throw_null();
    return 0;
  }
  if (pi->method_objs[i] == 0) {
    int32_t di = pi->method_entries[i];
    int32_t rdi = pi->method_resolved[i];
    if (rdi < 0 || rdi >= g_method_count) rdi = di;
    const jc_proxy_method *rm = &g_methods[rdi];
    jc_member *m = new_member();
    m->kind = 0;
    m->access = rm->access;
    m->pcount = rm->pcount;
    m->cls = pi->method_owners[i] != NULL ? pi->method_owners[i] : rm->iface;
    m->name = rm->name;
    m->desc = rm->desc;
    m->fn = NULL;
    m->exceptions = rm->exceptions;
    m->exception_count = rm->exception_count;
    pi->method_objs[i] = make_member_object("java/lang/reflect/Method", m);
  }
  return pi->method_objs[i];
}

int64_t jc_proxy_invoke_handler(int64_t handler, int64_t proxy, int64_t method,
                                int64_t args, void *fn, const char *name,
                                const char *desc) {
  if (fn == NULL) {
    proxy_throw("java/lang/AssertionError", "missing proxy handler invoke");
    return 0;
  }
  int64_t result = 0;
  if (jc_call_caught4(fn, handler, proxy, method, args, &result) == 0) {
    return result;
  }
  int64_t exc = result;
  if (exc == 0) {
    proxy_throw("java/lang/NullPointerException", "null");
    return 0;
  }
  jc_class *rt = jc_class_for_name("java/lang/RuntimeException");
  jc_class *err = jc_class_for_name("java/lang/Error");
  if ((rt != NULL && jc_instanceof(exc, rt)) ||
      (err != NULL && jc_instanceof(exc, err))) {
    jc_throw(exc);
    return 0;
  }
  jc_proxy_class *pi = find_info(jc_class_of(proxy));
  int32_t ei = find_proxy_entry(pi, name, desc);
  if (ei >= 0 && pi->method_excs != NULL) {
    jc_class **declared = pi->method_excs[ei];
    int32_t dc = pi->method_exc_counts[ei];
    for (int32_t i = 0; i < dc; i++) {
      if (declared[i] != NULL && jc_instanceof(exc, declared[i])) {
        jc_throw(exc);
        return 0;
      }
    }
  }
  jc_class *uk = jc_class_for_name("java/lang/reflect/UndeclaredThrowableException");
  if (uk == NULL) uk = jc_class_for_name("java/lang/RuntimeException");
  jc_object *t = (jc_object *)jc_alloc(uk);
  jc_undeclared_init_cause((int64_t)(intptr_t)t, exc);
  jc_throw((int64_t)(intptr_t)t);
  return 0;
}

int64_t jc_proxy_return_unbox(int64_t value, int32_t kind) {
  if (value == 0) jc_throw_null();
  jc_class *want = box_class_for_kind(kind);
  jc_class *got = jc_class_of(value);
  if (want != NULL && (got != want)) {
    if (got == NULL || strcmp(got->name, want->name) != 0) {
      jc_throw_classcast();
      return 0;
    }
  }
  return jc_unbox(value);
}

int32_t jc_proxy_class_method_count(jc_class *k) {
  jc_proxy_class *pi = find_info(k);
  return pi != NULL ? pi->method_count : 0;
}

int32_t jc_proxy_class_method_info(jc_class *k, int32_t index, const char **name,
                                  const char **desc, int32_t *access, int32_t *pcount,
                                  void **fn) {
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL || index < 0 || index >= pi->method_count) return 0;
  int32_t di = pi->method_entries[index];
  if (di < 0 || di >= g_method_count) return 0;
  const jc_proxy_method *m = &g_methods[di];
  if (name != NULL) *name = m->name;
  if (desc != NULL) *desc = m->desc;
  if (access != NULL) *access = (m->access & 0x0080) | 0x0001 | 0x0010;
  if (pcount != NULL) *pcount = m->pcount;
  if (fn != NULL) *fn = pi->method_fns[index];
  return 1;
}

int64_t jc_proxy_class_method_object(jc_class *k, int32_t index) {
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL || index < 0 || index >= pi->method_count) return 0;
  int32_t di = pi->method_entries[index];
  if (di < 0 || di >= g_method_count) return 0;
  const jc_proxy_method *pm = &g_methods[di];
  jc_member *m = new_member();
  m->kind = 0;
  m->access = (pm->access & 0x0080) | 0x0001 | 0x0010;
  m->pcount = pm->pcount;
  m->cls = k;
  m->name = pm->name;
  m->desc = pm->desc;
  m->fn = pi->method_fns[index];
  if (pi->method_excs != NULL) {
    m->exceptions = pi->method_excs[index];
    m->exception_count = pi->method_exc_counts[index];
  }
  return make_member_object("java/lang/reflect/Method", m);
}

static int64_t proxy_ctor_fn8(int64_t self, int64_t h, int64_t a2, int64_t a3,
                              int64_t a4, int64_t a5, int64_t a6, int64_t a7) {
  (void)a2; (void)a3; (void)a4; (void)a5; (void)a6; (void)a7;
  if (h == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)self + 8) = h;
  return 0;
}

int64_t jc_proxy_class_constructor_object(jc_class *k) {
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL) return 0;
  if (pi->constructor_obj != 0) return pi->constructor_obj;
  jc_member *m = new_member();
  m->kind = 1;
  m->access = 0x0001;
  m->pcount = 2;
  m->cls = k;
  m->name = "<init>";
  m->desc = "(Ljava/lang/reflect/InvocationHandler;)V";
  m->fn = (void *)proxy_ctor_fn8;
  pi->constructor_obj = make_member_object("java/lang/reflect/Constructor", m);
  return pi->constructor_obj;
}

int32_t jc_proxy_dispatch_equals(int64_t a, int64_t b) {
  if (a == 0) return 0;
  jc_class *k = jc_class_of(a);
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL) return -1;
  void *fn = jc_proxy_impl_fn("equals", "(Ljava/lang/Object;)Z");
  if (fn == NULL) return 0;
  int64_t (*f)(int64_t, int64_t) = (int64_t (*)(int64_t, int64_t))fn;
  return (int32_t)f(a, b);
}

int32_t jc_proxy_dispatch_hashCode(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL) return -1;
  void *fn = jc_proxy_impl_fn("hashCode", "()I");
  if (fn == NULL) return 0;
  int64_t (*f)(int64_t) = (int64_t (*)(int64_t))fn;
  return (int32_t)f(o);
}

int64_t jc_proxy_dispatch_toString(int64_t o) {
  if (o == 0) return jc_string_from_utf8("null", 4);
  jc_class *k = jc_class_of(o);
  jc_proxy_class *pi = find_info(k);
  if (pi == NULL) return 0;
  void *fn = jc_proxy_impl_fn("toString", "()Ljava/lang/String;");
  if (fn == NULL) return 0;
  int64_t (*f)(int64_t) = (int64_t (*)(int64_t))fn;
  return f(o);
}

int32_t jc_proxy_method_matches_default(jc_class *proxy_cls, jc_class *owner,
                                        const char *name, const char *desc) {
  jc_proxy_class *pi = find_info(proxy_cls);
  if (pi == NULL || owner == NULL || name == NULL || desc == NULL) return 0;
  jc_class *canon_owner = jc_class_canonical(owner);
  char target[600];
  char ssig[512];
  short_signature(desc, ssig, sizeof ssig);
  snprintf(target, sizeof target, "%s%s", name, ssig);
  for (int32_t i = 0; i < pi->direct_count; i++) {
    const jc_proxy_iface *tab = find_iface_entry(pi->direct[i]);
    if (tab == NULL) continue;
    for (int32_t j = 0; j < tab->count; j++) {
      int32_t di = tab->indices[j];
      if (di < 0 || di >= g_method_count) continue;
      const jc_proxy_method *m = &g_methods[di];
      char msig[600];
      char mss[512];
      short_signature(m->desc, mss, sizeof mss);
      snprintf(msig, sizeof msig, "%s%s", m->name, mss);
      if (strcmp(msig, target) != 0) continue;
      if (same_class(m->iface, canon_owner) && (m->access & 0x0400) == 0 &&
          (m->access & 0x0008) == 0) {
        return 1;
      }
      break;
    }
  }
  return 0;
}

void *jc_proxy_default_fn(jc_class *owner, const char *name, const char *desc) {
  if (owner == NULL || name == NULL || desc == NULL) return NULL;
  return jc_reflect_method_fn(jc_class_canonical(owner), name, desc);
}

int64_t jc_proxy_invoke_default(int64_t proxy, int64_t method, int64_t args) {
  if (proxy == 0 || method == 0) jc_throw_null();
  jc_class *pk = jc_class_of(proxy);
  if (find_info(pk) == NULL) {
    proxy_throw("java/lang/IllegalArgumentException", "'proxy' is not a proxy instance");
    return 0;
  }
  jc_member *m = *(jc_member **)((char *)(intptr_t)method + 8);
  if (m == NULL || m->kind != 0) {
    proxy_throw("java/lang/IllegalArgumentException", "not a method");
    return 0;
  }
  if (!jc_reflect_member_isDefault(method)) {
    char msg[700];
    snprintf(msg, sizeof msg, "\"%s\" is not a default method", m->name != NULL ? m->name : "");
    proxy_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  if (!jc_proxy_method_matches_default(pk, m->cls, m->name, m->desc)) {
    char msg[700];
    snprintf(msg, sizeof msg,
             "\"%s\" is not a method declared in the proxy class",
             m->name != NULL ? m->name : "");
    proxy_throw("java/lang/IllegalArgumentException", msg);
    return 0;
  }
  void *fn = jc_proxy_default_fn(m->cls, m->name, m->desc);
  if (fn == NULL) {
    proxy_throw("java/lang/UnsupportedOperationException",
                "default method body is not compiled");
    return 0;
  }
  const char *p = strchr(m->desc, '(');
  if (p == NULL) p = m->desc;
  else p++;
  int64_t argv[8] = {proxy, 0, 0, 0, 0, 0, 0, 0};
  int32_t n = 1;
  int32_t argc = 0;
  if (args != 0) argc = ((jc_array *)(intptr_t)args)->length;
  int64_t *slots = args != 0 ? (int64_t *)((jc_array *)(intptr_t)args)->data : NULL;
  int32_t i = 0;
  while (*p != ')' && *p != '\0') {
    if (n >= 8) {
      proxy_throw("java/lang/UnsupportedOperationException",
                  "default method has too many arguments");
      return 0;
    }
    while (*p == '[') p++;
    char kind = 'L';
    if (*p == 'L') {
      while (*p != '\0' && *p != ';') p++;
      if (*p == ';') p++;
    } else {
      kind = *p;
      if (*p != '\0') p++;
    }
    if (i >= argc || slots == NULL) jc_throw_null();
    int64_t v = slots[i++];
    int32_t kc = desc_char_index(kind);
    if (kc != 0) {
      if (v == 0) jc_throw_null();
      jc_class *want = box_class_for_kind(kc);
      jc_class *got = jc_class_of(v);
      if (want != NULL && (got == NULL || strcmp(got->name, want->name) != 0)) {
        jc_throw_classcast();
        return 0;
      }
      argv[n++] = jc_unbox(v);
    } else {
      argv[n++] = v;
    }
  }
  int64_t out = 0;
  jc_class *owner = jc_class_canonical(m->cls);
  if (jc_call_with_loader_caught(owner, fn, argv, n, &out) != 0) {
    jc_throw(out);
    return 0;
  }
  const char *rd = return_desc(m->desc);
  int32_t rk = desc_char_index(*rd);
  if (*rd == 'V') return 0;
  if (rk != 0) {
    jc_class *bk = box_class_for_kind(rk);
    if (bk == NULL) return 0;
    return jc_box(bk, out);
  }
  return out;
}
