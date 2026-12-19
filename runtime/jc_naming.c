/* JNDI runtime: contexts, names, references, attributes, SPI factories and
 * the built-in DNS, LDAP and RMI providers. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#else
#include <winsock2.h>
#include <ws2tcpip.h>
#ifndef socklen_t
typedef int socklen_t;
#endif
#endif

static const char *const jn_strings[] = {
  "java.naming.factory.initial",
  "java.naming.factory.object",
  "java.naming.factory.state",
  "java.naming.factory.url.pkgs",
  "java.naming.factory.control",
  "java.naming.provider.url",
  "java.naming.dns.url",
  "java.naming.security.principal",
  "java.naming.security.credentials",
  "java.naming.security.authentication",
  "java.naming.security.protocol",
  "java.naming.language",
  "java.naming.applet",
  "java.naming.ldap.starttls",
  "java.naming.authoritative",
  "java.naming.batchsize",
  "java.naming.ldap.version",
  "java.naming.referral",
  "java.naming.ldap.criticality",
  "java.naming.ldap.attributes.binary",
  "java.naming.ldap.factory.socket",
  "java.naming.ldap.referrals",
  "java.naming.ldap.derefAliases",
  "java.naming.ldap.typesOnly",
  "java.naming.ldap.controls",
  "java.naming.ldap.sortkey",
  "java.naming.ldap.sortkeys",
  "java.naming.ldap.typesOnly",
  "java.naming.sasl",
  "java.naming.corba.orb",
  "java.naming.rmi.security.manager",
  "java.naming.version",
  "jndi.properties",
  "LinkAddress",
  "factory",
  "factory.location",
  "javaReferenceAddress",
  "javaClassName",
  "javaSerializedData",
  "javaFactory",
  "javaCodeBase",
  "javaNamingReference",
  "dns",
  "ldap",
  "rmi",
  "com.sun.jndi.dns.DnsContextFactory",
  "com.sun.jndi.ldap.LdapCtxFactory",
  "com.sun.jndi.rmi.registry.RegistryContextFactory",
  "com.sun.jndi.url.dns.dnsURLContextFactory",
  "com.sun.jndi.url.ldap.ldapURLContextFactory",
  "com.sun.jndi.url.rmi.rmiURLContextFactory",
  "com.sun.jndi.rmi.registry.RegistryContext",
  "com.sun.jndi.ldap.LdapCtx",
  "com.sun.jndi.dns.DnsContext",
  "java:comp/env",
};

#define JN_HOST_CAP 512
#ifndef JC_SOCK_CLOSE
#ifdef _WIN32
#define JC_SOCK_CLOSE closesocket
#else
#define JC_SOCK_CLOSE close
#endif
#endif

int64_t jc_jndi_attrs_toString(int64_t o);
int64_t jc_jndi_name_addAll_at(int64_t o, int32_t idx, int64_t other);
void jc_jndi_attr_clear(int64_t o);
int32_t jc_jndi_attr_add(int64_t o, int64_t v);
int64_t jc_jndi_attrs_put_sv(int64_t o, int64_t id, int64_t val);
int64_t jc_jndi_attrs_put_attr(int64_t o, int64_t attr);
static int64_t jn_enum_from_list(int64_t list);
static char *jn_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 4 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
      uint32_t lo = str->chars[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i++; }
    }
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xF0 | (c >> 18)); out[n++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = '\0';
  return out;
}

static int64_t jn_str(const char *s) {
  return jc_string_from_utf8(s != NULL ? s : "", s != NULL ? (int32_t)strlen(s) : 0);
}

static int64_t jn_strn(const char *s, size_t n) {
  return jc_string_from_utf8(s != NULL ? s : "", (int32_t)n);
}

static char *jn_dup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *jn_dup_n(const char *s, size_t n) {
  char *p = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(p, s, n);
  p[n] = 0;
  return p;
}

static int64_t jn_new(const char *clsname) {
  jc_class *k = jc_class_for_name(clsname);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t jn_exception(const char *clsname, const char *msg, int64_t cause) {
  jc_class *k = jc_class_for_name(clsname);
  if (k == NULL) k = jc_class_for_name("javax/naming/NamingException");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  if (cause != 0) jc_throwable_init_cause(o, msg ? jn_str(msg) : 0, cause);
  else jc_throwable_init(o, msg ? jn_str(msg) : 0);
  return o;
}

static void jn_throw(const char *clsname, const char *msg) {
  jc_throw(jn_exception(clsname, msg, 0));
}

static int jn_class_is(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  for (; k != NULL; k = k->super) {
    if (k->name != NULL && strcmp(k->name, name) == 0) return 1;
  }
  return 0;
}

static int jn_str_eq(int64_t a, int64_t b) { return jc_str_equals(a, b); }

static int jn_obj_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_obj_equals(a, b);
}

/* ------------------------------------------------------- generic callbacks */

static int64_t jn_call_java(void *fn, int nargs, const int64_t *args, int has_ret) {
  if (fn == NULL) {
    jn_throw("javax/naming/NamingException", "callback method is not available");
    return 0;
  }
  int64_t res = 0, exc = 0;
  int rc = jc_java_call_caught(fn, nargs, args, has_ret, &res, &exc);
  if (rc == 1) {
    if (exc != 0) jc_throw(exc);
    jn_throw("javax/naming/NamingException", "callback failed");
    return 0;
  }
  if (rc != 0) {
    jn_throw("javax/naming/NamingException", "callback invocation failed");
    return 0;
  }
  return has_ret ? res : 0;
}

static void *jn_iface_fn(int64_t obj, const char *iface, const char *name, const char *desc) {
  if (obj == 0) return NULL;
  jc_class *k = jc_class_of(obj);
  if (k == NULL) return NULL;
  void *fn = NULL;
  if (iface != NULL) {
    jc_class *ik = jc_class_for_name(iface);
    if (ik != NULL) fn = jc_itab_lookup_opt(k, ik, name, desc);
  }
  if (fn == NULL) fn = jc_reflect_method_fn(k, name, desc);
  return fn;
}

static int64_t jn_call_obj(int64_t obj, const char *iface, const char *name, const char *desc,
                           int nargs, const int64_t *args, int has_ret) {
  void *fn = jn_iface_fn(obj, iface, name, desc);
  if (fn != NULL) {
    int64_t a[8];
    int n = 0;
    if (iface != NULL && iface[0] != '\0') {
      a[n++] = obj;
      for (int i = 0; i < nargs && n < 8; i++) a[n++] = args[i];
      return jn_call_java(fn, n, a, has_ret);
    }
    for (int i = 0; i < nargs && n < 8; i++) a[n++] = args[i];
    return jn_call_java(fn, n, a, has_ret);
  }
  if (jc_reflect_method_fn(jc_class_of(obj), name, desc) == NULL) {
    jn_throw("javax/naming/OperationNotSupportedException", name);
  }
  return 0;
}

static int64_t jn_call_ctx(int64_t ctx, const char *name, const char *desc, int nargs,
                           const int64_t *args, int has_ret) {
  return jn_call_obj(ctx, "javax/naming/Context", name, desc, nargs, args, has_ret);
}

static int64_t jn_call_dir(int64_t ctx, const char *name, const char *desc, int nargs,
                           const int64_t *args, int has_ret) {
  return jn_call_obj(ctx, "javax/naming/directory/DirContext", name, desc, nargs, args, has_ret);
}

/* ---------------------------------------------------------- map / env utils */

static int64_t jn_map_new(void) {
  int64_t m = jn_new("java/util/Hashtable");
  jc_map_init(m);
  return m;
}

static int64_t jn_map_copy(int64_t src) {
  int64_t m = jn_map_new();
  if (src != 0) {
    jc_map *sm = (jc_map *)(intptr_t)src;
    for (int32_t i = 0; i < sm->size; i++) jc_map_put(m, sm->keys[i], sm->vals[i]);
  }
  return m;
}

static int64_t jn_env_get(int64_t env, const char *key) {
  if (env == 0) return 0;
  return jc_map_get(env, jn_str(key));
}

static int64_t jn_env_get_any(int64_t env, const char *key) {
  int64_t v = jn_env_get(env, key);
  if (v != 0) return v;
  return jc_system_getProperty(jn_str(key));
}

static void jn_env_put(int64_t env, const char *key, int64_t val) {
  if (env == 0) return;
  jc_map_put(env, jn_str(key), val);
}

/* ------------------------------------------------------------- name model */

typedef struct jn_name {
  int32_t n;
  int32_t cap;
  char **parts;
  int32_t composite;
  int32_t ldap;
  char sep;
  char esc;
} jn_name;

static int64_t jn_ldap_parse_name(const char *s);

static jn_name *jn_name_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_name **slot = (jn_name **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_name *n = (jn_name *)GC_MALLOC(sizeof(jn_name));
    memset(n, 0, sizeof *n);
    n->sep = '.';
    n->esc = '\\';
    *slot = n;
  }
  return *slot;
}

static void jn_name_add_part(jn_name *n, const char *p, size_t len) {
  if (n->n == n->cap) {
    int32_t nc = n->cap ? n->cap * 2 : 4;
    char **np = (char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
    if (n->n > 0) memcpy(np, n->parts, sizeof(char *) * (size_t)n->n);
    n->parts = np;
    n->cap = nc;
  }
  n->parts[n->n++] = jn_dup_n(p, len);
}

static void jn_name_init_parts(jn_name *n, int composite) {
  n->n = 0;
  n->cap = 0;
  n->parts = NULL;
  n->composite = composite;
  n->ldap = 0;
  n->sep = '.';
  n->esc = '\\';
}

static void jn_parse_composite(jn_name *n, const char *s) {
  if (s == NULL || *s == '\0') return;
  const char *p = s;
  while (*p) {
    /* skip separators; empty string means no components but "/" yields empty components */
    char *buf = (char *)GC_MALLOC(strlen(s) + 1);
    size_t len = 0;
    while (*p && *p != '/') {
      if (*p == '\\' && p[1]) { p++; buf[len++] = *p++; continue; }
      if (*p == '"') {
        p++;
        while (*p && *p != '"') {
          if (*p == '\\' && p[1]) { p++; buf[len++] = *p++; continue; }
          buf[len++] = *p++;
        }
        if (*p == '"') p++;
        continue;
      }
      buf[len++] = *p++;
    }
    jn_name_add_part(n, buf, len);
    if (*p == '/') p++;
  }
}

static void jn_parse_compound(jn_name *n, const char *s, char sep, char esc) {
  if (s == NULL || *s == '\0') return;
  const char *p = s;
  while (1) {
    char *buf = (char *)GC_MALLOC(strlen(s) + 1);
    size_t len = 0;
    while (*p && *p != sep) {
      if (*p == esc && p[1]) { p++; buf[len++] = *p++; continue; }
      buf[len++] = *p++;
    }
    jn_name_add_part(n, buf, len);
    if (*p != sep) break;
    p++;
  }
}

static int64_t jn_name_to_string_obj(jn_name *n) {
  int64_t sb = jc_sb_new();
  if (n->ldap) {
    for (int32_t i = n->n - 1; i >= 0; i--) {
      if (i != n->n - 1) jc_sb_append_char(sb, ',');
      const char *p = n->parts[i];
      for (; *p; p++) jc_sb_append_char(sb, (unsigned char)*p);
    }
    return jc_sb_to_string(sb);
  }
  for (int32_t i = 0; i < n->n; i++) {
    if (i > 0) jc_sb_append_char(sb, n->composite ? '/' : n->sep);
    const char *p = n->parts[i];
    if (n->composite) {
      int quote = strchr(p, '/') != NULL || strchr(p, '"') != NULL || strchr(p, '\\') != NULL;
      if (quote) jc_sb_append_char(sb, '"');
      for (; *p; p++) {
        if (quote && (*p == '"' || *p == '\\')) jc_sb_append_char(sb, '\\');
        jc_sb_append_char(sb, (unsigned char)*p);
      }
      if (quote) jc_sb_append_char(sb, '"');
    } else {
      for (; *p; p++) {
        if (*p == n->sep || *p == n->esc) jc_sb_append_char(sb, n->esc);
        jc_sb_append_char(sb, (unsigned char)*p);
      }
    }
  }
  return jc_sb_to_string(sb);
}

static int64_t jn_name_parse(const char *s, int composite) {
  int64_t o = jn_new(composite ? "javax/naming/CompositeName" : "javax/naming/CompoundName");
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, composite);
  if (composite) jn_parse_composite(n, s);
  else jn_parse_compound(n, s, '.', '\\');
  return o;
}

static int64_t jn_to_name_str(int64_t val) {
  if (val == 0) return 0;
  jc_class *k = jc_class_of(val);
  if (k == NULL) return val;
  if (k->name && strcmp(k->name, "java/lang/String") == 0) return val;
  if (jn_class_is(val, "javax/naming/Name")) {
    const char *n = k->name;
    /* Builtin names are handled directly to avoid recursion. */
    if (n && (strcmp(n, "javax/naming/CompositeName") == 0 || strcmp(n, "javax/naming/CompoundName") == 0 ||
              strcmp(n, "javax/naming/ldap/LdapName") == 0)) {
      return jn_name_to_string_obj(jn_name_of(val));
    }
    return jc_obj_toString(val);
  }
  return jc_obj_toString(val);
}

static char *jn_name_cstr(int64_t val) {
  if (val == 0) return NULL;
  int64_t s = jn_to_name_str(val);
  return s ? jn_utf8(s) : NULL;
}

/* Names */
void jc_jndi_name_init(int64_t o) {
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, jn_class_is(o, "javax/naming/CompositeName"));
  if (jn_class_is(o, "javax/naming/ldap/LdapName")) { n->sep = ','; n->ldap = 1; }
}
void jc_jndi_name_init_str(int64_t o, int64_t s) {
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, jn_class_is(o, "javax/naming/CompositeName"));
  if (jn_class_is(o, "javax/naming/ldap/LdapName")) { n->sep = ','; n->ldap = 1; }
  char *p = jn_utf8(s);
  if (n->composite) jn_parse_composite(n, p);
  else jn_parse_compound(n, p, n->sep, n->esc);
}
void jc_jndi_name_init_syntax(int64_t o, int64_t s, int64_t props) {
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, 0);
  n->sep = 0;
  if (props != 0) {
    int64_t sep = jc_map_get(props, jn_str("jndi.syntax.separator"));
    int64_t esc = jc_map_get(props, jn_str("jndi.syntax.escape"));
    char *ssep = jn_utf8(sep);
    char *sesc = jn_utf8(esc);
    if (ssep && ssep[0]) n->sep = ssep[0];
    if (sesc && sesc[0]) n->esc = sesc[0];
  }
  if (n->sep == 0) jn_name_add_part(n, jn_utf8(s), strlen(jn_utf8(s)));
  else jn_parse_compound(n, jn_utf8(s), n->sep, n->esc);
}
void jc_jndi_name_init_enum(int64_t o, int64_t en) {
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, jn_class_is(o, "javax/naming/CompositeName"));
  if (en == 0) return;
  while (jn_call_obj(en, "java/util/Enumeration", "hasMoreElements", "()Z", 0, NULL, 1)) {
    int64_t v = jn_call_obj(en, "java/util/Enumeration", "nextElement", "()Ljava/lang/Object;", 0, NULL, 1);
    char *p = jn_utf8(v);
    if (p) {
      char *buf = (char *)GC_MALLOC(strlen(p) + 1);
      size_t len = 0;
      for (const char *q = p; *q; q++) {
        if (n->composite && *q == '\\' && q[1]) { q++; buf[len++] = *q; continue; }
        if (!n->composite && *q == n->esc && q[1]) { q++; buf[len++] = *q; continue; }
        buf[len++] = *q;
      }
      jn_name_add_part(n, buf, len);
    }
  }
}
int64_t jc_jndi_name_toString(int64_t o) { return jn_name_to_string_obj(jn_name_of(o)); }
int32_t jc_jndi_name_size(int64_t o) { return jn_name_of(o)->n; }
int32_t jc_jndi_name_isEmpty(int64_t o) { return jn_name_of(o)->n == 0; }
int64_t jc_jndi_name_get(int64_t o, int32_t i) {
  jn_name *n = jn_name_of(o);
  if (i < 0 || i >= n->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "name index");
  return jn_str(n->parts[i]);
}
int32_t jc_jndi_name_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if ((int32_t)(jc_class_of(a) != jc_class_of(b)) != 0) {
    if (!jn_class_is(b, "javax/naming/Name")) return 0;
  }
  jn_name *na = jn_name_of(a);
  if (!jn_class_is(b, "javax/naming/CompositeName") && !jn_class_is(b, "javax/naming/CompoundName") &&
      !jn_class_is(b, "javax/naming/ldap/LdapName")) {
    int64_t s = jn_to_name_str(b);
    return jc_str_equals(jn_name_to_string_obj(na), s);
  }
  jn_name *nb = jn_name_of(b);
  if (na->n != nb->n) return 0;
  if (na->ldap && nb->ldap) {
    for (int32_t i = 0; i < na->n; i++)
      if (strcasecmp(na->parts[i], nb->parts[i]) != 0) return 0;
    return 1;
  }
  for (int32_t i = 0; i < na->n; i++) if (strcmp(na->parts[i], nb->parts[i]) != 0) return 0;
  return 1;
}
int32_t jc_jndi_name_hashCode(int64_t o) {
  jn_name *n = jn_name_of(o);
  int32_t h = 0;
  for (int32_t i = 0; i < n->n; i++) h = h * 31 + (int32_t)strlen(n->parts[i]);
  return h;
}
int32_t jc_jndi_name_compareTo(int64_t a, int64_t b) {
  int64_t sa = jn_name_to_string_obj(jn_name_of(a));
  int64_t sb = jn_to_name_str(b);
  if (jn_class_is(b, "javax/naming/CompositeName") || jn_class_is(b, "javax/naming/CompoundName") ||
      jn_class_is(b, "javax/naming/ldap/LdapName"))
    sb = jn_name_to_string_obj(jn_name_of(b));
  if (jn_name_of(a)->ldap) return jc_str_compareToIgnoreCase(sa, sb);
  return jc_str_compareTo(sa, sb);
}
int64_t jc_jndi_name_getAll(int64_t o) {
  jn_name *n = jn_name_of(o);
  int64_t list = jn_new("java/util/ArrayList");
  jc_list_init(list);
  for (int32_t i = 0; i < n->n; i++) jc_list_add(list, jn_str(n->parts[i]));
  int64_t en = jn_new("jc/JndiEnum");
  *(int64_t *)((char *)(intptr_t)en + 8) = list;
  *(int32_t *)((char *)(intptr_t)en + 16) = 0;
  *(int32_t *)((char *)(intptr_t)en + 20) = 0;
  return en;
}
static int64_t jn_name_from_parts(jn_name *src, int32_t from, int32_t to) {
  int64_t o = jn_new(src->ldap ? "javax/naming/ldap/LdapName" :
                     src->composite ? "javax/naming/CompositeName" : "javax/naming/CompoundName");
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, src->composite);
  n->ldap = src->ldap;
  n->sep = src->sep; n->esc = src->esc;
  for (int32_t i = from; i < to; i++) jn_name_add_part(n, src->parts[i], strlen(src->parts[i]));
  return o;
}
int64_t jc_jndi_name_getPrefix(int64_t o, int32_t n) {
  jn_name *nm = jn_name_of(o);
  if (n < 0 || n > nm->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "prefix");
  return jn_name_from_parts(nm, 0, n);
}
int64_t jc_jndi_name_getSuffix(int64_t o, int32_t n) {
  jn_name *nm = jn_name_of(o);
  if (n < 0 || n > nm->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "suffix");
  return jn_name_from_parts(nm, n, nm->n);
}
int64_t jc_jndi_name_clone(int64_t o) {
  jn_name *nm = jn_name_of(o);
  return jn_name_from_parts(nm, 0, nm->n);
}
int32_t jc_jndi_name_startsWith(int64_t o, int64_t p) {
  jn_name *a = jn_name_of(o);
  int64_t ps = jn_to_name_str(p);
  char *cs = jn_utf8(ps);
  int64_t pn = a->ldap ? jn_ldap_parse_name(cs) : jn_name_parse(cs, a->composite);
  jn_name *b = jn_name_of(pn);
  if (b->n > a->n) return 0;
  for (int32_t i = 0; i < b->n; i++) if (strcmp(a->parts[i], b->parts[i]) != 0) return 0;
  return 1;
}
int32_t jc_jndi_name_endsWith(int64_t o, int64_t p) {
  jn_name *a = jn_name_of(o);
  int64_t ps = jn_to_name_str(p);
  char *cs = jn_utf8(ps);
  int64_t pn = a->ldap ? jn_ldap_parse_name(cs) : jn_name_parse(cs, a->composite);
  jn_name *b = jn_name_of(pn);
  if (b->n > a->n) return 0;
  int32_t off = a->n - b->n;
  for (int32_t i = 0; i < b->n; i++) if (strcmp(a->parts[off + i], b->parts[i]) != 0) return 0;
  return 1;
}
int64_t jc_jndi_name_add(int64_t o, int64_t comp) {
  jn_name *n = jn_name_of(o);
  char *p = jn_utf8(comp);
  jn_name_add_part(n, p, strlen(p));
  return o;
}
int64_t jc_jndi_name_add_at(int64_t o, int32_t idx, int64_t comp) {
  jn_name *n = jn_name_of(o);
  if (idx < 0 || idx > n->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "add");
  char *p = jn_utf8(comp);
  jn_name_add_part(n, "", 0);
  for (int32_t i = n->n - 1; i > idx; i--) n->parts[i] = n->parts[i - 1];
  n->parts[idx] = jn_dup(p);
  return o;
}
int64_t jc_jndi_name_addAll(int64_t o, int64_t other) {
  return jc_jndi_name_addAll_at(o, jn_name_of(o)->n, other);
}
int64_t jc_jndi_name_addAll_at(int64_t o, int32_t idx, int64_t other) {
  int64_t on = other;
  if (!jn_class_is(other, "javax/naming/CompositeName") && !jn_class_is(other, "javax/naming/CompoundName") &&
      !jn_class_is(other, "javax/naming/ldap/LdapName")) {
    char *cs = jn_utf8(jn_to_name_str(other));
    on = jn_name_of(o)->ldap ? jn_ldap_parse_name(cs) : jn_name_parse(cs, jn_name_of(o)->composite);
  }
  jn_name *b = jn_name_of(on);
  for (int32_t i = 0; i < b->n; i++) jc_jndi_name_add_at(o, idx + i, jn_str(b->parts[i]));
  return o;
}
int64_t jc_jndi_name_remove(int64_t o, int32_t idx) {
  jn_name *n = jn_name_of(o);
  if (idx < 0 || idx >= n->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "remove");
  int64_t old = jn_str(n->parts[idx]);
  for (int32_t i = idx; i + 1 < n->n; i++) n->parts[i] = n->parts[i + 1];
  n->n--;
  return old;
}
void jc_jndi_nameparser_init(int64_t o) { jc_jndi_name_init(o); }
int64_t jc_jndi_parse_name(int64_t o, int64_t s) {
  (void)o;
  return jn_name_parse(jn_utf8(s), 0);
}

/* --------------------------------------------------------- NameClassPair etc */

typedef struct jn_ncp {
  int64_t name;
  int64_t cls;
  int32_t relative;
  int32_t pad;
} jn_ncp;

typedef struct jn_binding {
  jn_ncp base;
  int64_t obj;
} jn_binding;

typedef struct jn_sr {
  jn_binding base;
  int64_t attrs;
} jn_sr;

static jn_ncp *jn_ncp_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_ncp **slot = (jn_ncp **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_ncp *s = (jn_ncp *)GC_MALLOC(sizeof(jn_ncp));
    memset(s, 0, sizeof *s);
    *slot = s;
  }
  return *slot;
}
static jn_binding *jn_binding_of(int64_t o) { return (jn_binding *)jn_ncp_of(o); }
static jn_sr *jn_sr_of(int64_t o) { return (jn_sr *)jn_ncp_of(o); }

static int64_t jn_class_name_of_obj(int64_t obj) {
  if (obj == 0) return jn_str("");
  jc_class *k = jc_class_of(obj);
  if (k == NULL) return jn_str("");
  char *raw = (char *)k->name;
  if (!raw) return jn_str("");
  char *buf = (char *)GC_MALLOC(strlen(raw) + 1);
  size_t n = 0;
  for (const char *p = raw; *p; p++) buf[n++] = *p == '/' ? '.' : *p;
  buf[n] = 0;
  return jn_str(buf);
}

void jc_jndi_ncp_init(int64_t o, int64_t name, int64_t cls) {
  jn_ncp *s = jn_ncp_of(o);
  s->name = name; s->cls = cls; s->relative = 1;
}
void jc_jndi_ncp_init_rel(int64_t o, int64_t name, int64_t cls, int32_t rel) {
  jn_ncp *s = jn_ncp_of(o);
  s->name = name; s->cls = cls; s->relative = rel ? 1 : 0;
}
int64_t jc_jndi_ncp_getName(int64_t o) { return jn_ncp_of(o)->name; }
int64_t jc_jndi_ncp_getClassName(int64_t o) { return jn_ncp_of(o)->cls; }
int32_t jc_jndi_ncp_isRelative(int64_t o) { return jn_ncp_of(o)->relative; }
void jc_jndi_ncp_setName(int64_t o, int64_t n) { jn_ncp_of(o)->name = n; }
void jc_jndi_ncp_setClassName(int64_t o, int64_t n) { jn_ncp_of(o)->cls = n; }
void jc_jndi_ncp_setRelative(int64_t o, int32_t r) { jn_ncp_of(o)->relative = r ? 1 : 0; }
int64_t jc_jndi_ncp_toString(int64_t o) {
  jn_ncp *s = jn_ncp_of(o);
  int64_t sb = jc_sb_new();
  if (!s->relative) jc_sb_append_str(sb, jn_str("(not relative)"));
  if (s->name) jc_sb_append_str(sb, jn_to_name_str(s->name));
  jc_sb_append_str(sb, jn_str(": "));
  if (s->cls) jc_sb_append_str(sb, s->cls);
  return jc_sb_to_string(sb);
}
void jc_jndi_binding_init(int64_t o, int64_t name, int64_t obj) {
  jn_binding *s = jn_binding_of(o);
  s->base.name = name; s->base.cls = jn_class_name_of_obj(obj); s->base.relative = 1; s->obj = obj;
}
void jc_jndi_binding_init_cls(int64_t o, int64_t name, int64_t cls, int64_t obj) {
  jn_binding *s = jn_binding_of(o);
  s->base.name = name; s->base.cls = cls; s->base.relative = 1; s->obj = obj;
}
void jc_jndi_binding_init_rel(int64_t o, int64_t name, int64_t obj, int32_t rel) {
  jc_jndi_binding_init(o, name, obj);
  jn_binding_of(o)->base.relative = rel ? 1 : 0;
}
void jc_jndi_binding_init_cls_rel(int64_t o, int64_t name, int64_t cls, int64_t obj, int32_t rel) {
  jc_jndi_binding_init_cls(o, name, cls, obj);
  jn_binding_of(o)->base.relative = rel ? 1 : 0;
}
int64_t jc_jndi_binding_getObject(int64_t o) { return jn_binding_of(o)->obj; }
void jc_jndi_binding_setObject(int64_t o, int64_t v) { jn_binding_of(o)->obj = v; }
int64_t jc_jndi_binding_getClassName(int64_t o) {
  jn_binding *s = jn_binding_of(o);
  if (s->base.cls == 0 && s->obj != 0) s->base.cls = jn_class_name_of_obj(s->obj);
  return s->base.cls;
}
int64_t jc_jndi_binding_toString(int64_t o) {
  jn_binding *s = jn_binding_of(o);
  int64_t sb = jc_sb_new();
  if (!s->base.relative) jc_sb_append_str(sb, jn_str("(not relative)"));
  if (s->base.name) jc_sb_append_str(sb, jn_to_name_str(s->base.name));
  jc_sb_append_str(sb, jn_str(": "));
  if (s->base.cls == 0 && s->obj != 0) s->base.cls = jn_class_name_of_obj(s->obj);
  if (s->base.cls) jc_sb_append_str(sb, s->base.cls);
  jc_sb_append_char(sb, ':');
  if (s->obj) jc_sb_append_obj(sb, s->obj);
  return jc_sb_to_string(sb);
}
void jc_jndi_sr_init(int64_t o, int64_t name, int64_t obj, int64_t attrs) {
  jc_jndi_binding_init(o, name, obj);
  jn_sr_of(o)->attrs = attrs;
}
void jc_jndi_sr_init_rel(int64_t o, int64_t name, int64_t obj, int64_t attrs, int32_t rel) {
  jc_jndi_binding_init_rel(o, name, obj, rel);
  jn_sr_of(o)->attrs = attrs;
}
int64_t jc_jndi_sr_getAttributes(int64_t o) { return jn_sr_of(o)->attrs; }
void jc_jndi_sr_setAttributes(int64_t o, int64_t a) { jn_sr_of(o)->attrs = a; }
int64_t jc_jndi_sr_toString(int64_t o) {
  jn_sr *s = jn_sr_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_jndi_binding_toString(o));
  jc_sb_append_char(sb, ':');
  if (s->attrs) jc_sb_append_str(sb, jc_jndi_attrs_toString(s->attrs));
  else jc_sb_append_str(sb, jn_str("null"));
  return jc_sb_to_string(sb);
}

/* --------------------------------------------------------- RefAddr/Reference */

typedef struct jn_refaddr {
  int64_t type;
  int64_t content;
  int32_t binary;
  int32_t pad;
} jn_refaddr;

static jn_refaddr *jn_refaddr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_refaddr **slot = (jn_refaddr **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_refaddr *a = (jn_refaddr *)GC_MALLOC(sizeof(jn_refaddr));
    memset(a, 0, sizeof *a);
    *slot = a;
  }
  return *slot;
}
void jc_jndi_refaddr_init(int64_t o, int64_t type) { jn_refaddr_of(o)->type = type; }
void jc_jndi_sref_init(int64_t o, int64_t type, int64_t content) {
  jn_refaddr *a = jn_refaddr_of(o);
  a->type = type; a->content = content; a->binary = 0;
}
void jc_jndi_bref_init(int64_t o, int64_t type, int64_t bytes) {
  jn_refaddr *a = jn_refaddr_of(o);
  a->type = type; a->content = bytes; a->binary = 1;
}
void jc_jndi_bref_init_range(int64_t o, int64_t type, int64_t bytes, int32_t off, int32_t len) {
  jc_class *ak = jc_class_for_name("[B");
  jc_array *src = (jc_array *)(intptr_t)bytes;
  if (src == NULL) jc_throw_null();
  if (off < 0 || len < 0 || off + len > src->length) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "range");
  jc_array *dst = (jc_array *)jc_newarray(ak, len, 1);
  if (len > 0) memcpy(dst->data, (uint8_t *)src->data + off, (size_t)len);
  jn_refaddr *a = jn_refaddr_of(o);
  a->type = type; a->content = (int64_t)(intptr_t)dst; a->binary = 1;
}
int64_t jc_jndi_refaddr_getType(int64_t o) { return jn_refaddr_of(o)->type; }
int64_t jc_jndi_refaddr_getContent(int64_t o) { return jn_refaddr_of(o)->content; }
int32_t jc_jndi_refaddr_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jn_refaddr *x = jn_refaddr_of(a);
  if (!jn_class_is(b, "javax/naming/RefAddr") && !jn_class_is(b, "javax/naming/StringRefAddr") && !jn_class_is(b, "javax/naming/BinaryRefAddr")) return 0;
  jn_refaddr *y = jn_refaddr_of(b);
  if (!jn_str_eq(x->type, y->type)) return 0;
  return jn_obj_eq(x->content, y->content);
}
int32_t jc_jndi_refaddr_hashCode(int64_t o) {
  jn_refaddr *a = jn_refaddr_of(o);
  return (int32_t)(a->type ? jc_str_hashCode(a->type) : 0) ^ (a->content ? 1 : 0);
}
int64_t jc_jndi_refaddr_toString(int64_t o) {
  jn_refaddr *a = jn_refaddr_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jn_str("Type: "));
  if (a->type) jc_sb_append_str(sb, a->type);
  jc_sb_append_str(sb, jn_str("\nContent: "));
  if (a->content) jc_sb_append_obj(sb, a->content);
  jc_sb_append_char(sb, '\n');
  return jc_sb_to_string(sb);
}

typedef struct jn_ref {
  int64_t class_name;
  int64_t factory;
  int64_t factory_loc;
  int32_t n;
  int32_t cap;
  int64_t *addrs;
} jn_ref;

static jn_ref *jn_ref_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_ref **slot = (jn_ref **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_ref *r = (jn_ref *)GC_MALLOC(sizeof(jn_ref));
    memset(r, 0, sizeof *r);
    *slot = r;
  }
  return *slot;
}
static void jn_ref_push(jn_ref *r, int64_t addr, int32_t at) {
  if (at < 0 || at > r->n) at = r->n;
  if (r->n == r->cap) {
    int32_t nc = r->cap ? r->cap * 2 : 4;
    int64_t *na = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (r->n) memcpy(na, r->addrs, sizeof(int64_t) * (size_t)r->n);
    r->addrs = na; r->cap = nc;
  }
  for (int32_t i = r->n; i > at; i--) r->addrs[i] = r->addrs[i - 1];
  r->addrs[at] = addr;
  r->n++;
}
void jc_jndi_reference_init(int64_t o, int64_t cls) {
  jn_ref *r = jn_ref_of(o); r->class_name = cls;
}
void jc_jndi_reference_init_addr(int64_t o, int64_t cls, int64_t addr) {
  jn_ref *r = jn_ref_of(o); r->class_name = cls;
  if (addr) jn_ref_push(r, addr, 0);
}
void jc_jndi_reference_init_fac(int64_t o, int64_t cls, int64_t fac, int64_t loc) {
  jn_ref *r = jn_ref_of(o); r->class_name = cls; r->factory = fac; r->factory_loc = loc;
}
void jc_jndi_reference_init_full(int64_t o, int64_t cls, int64_t addr, int64_t fac, int64_t loc) {
  jn_ref *r = jn_ref_of(o); r->class_name = cls; r->factory = fac; r->factory_loc = loc;
  if (addr) jn_ref_push(r, addr, 0);
}
int64_t jc_jndi_reference_getClassName(int64_t o) { return jn_ref_of(o)->class_name; }
int64_t jc_jndi_reference_getFactoryClassName(int64_t o) { return jn_ref_of(o)->factory; }
int64_t jc_jndi_reference_getFactoryClassLocation(int64_t o) { return jn_ref_of(o)->factory_loc; }
int32_t jc_jndi_reference_size(int64_t o) { return jn_ref_of(o)->n; }
int64_t jc_jndi_reference_get_i(int64_t o, int32_t i) {
  jn_ref *r = jn_ref_of(o);
  if (i < 0 || i >= r->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "ref index");
  return r->addrs[i];
}
int64_t jc_jndi_reference_get_s(int64_t o, int64_t type) {
  jn_ref *r = jn_ref_of(o);
  for (int32_t i = 0; i < r->n; i++) {
    jn_refaddr *a = jn_refaddr_of(r->addrs[i]);
    if (jn_str_eq(a->type, type)) return r->addrs[i];
  }
  return 0;
}
int64_t jc_jndi_reference_getAll(int64_t o) {
  jn_ref *r = jn_ref_of(o);
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int32_t i = 0; i < r->n; i++) jc_list_add(list, r->addrs[i]);
  int64_t en = jn_new("jc/JndiEnum");
  *(int64_t *)((char *)(intptr_t)en + 8) = list;
  *(int32_t *)((char *)(intptr_t)en + 16) = 0;
  *(int32_t *)((char *)(intptr_t)en + 20) = 0;
  return en;
}
void jc_jndi_reference_add(int64_t o, int64_t addr) {
  if (addr == 0) jc_throw_null();
  jn_ref *r = jn_ref_of(o); jn_ref_push(r, addr, r->n);
}
void jc_jndi_reference_add_at(int64_t o, int32_t at, int64_t addr) {
  if (addr == 0) jc_throw_null();
  jn_ref_push(jn_ref_of(o), addr, at);
}
int64_t jc_jndi_reference_remove(int64_t o, int32_t at) {
  jn_ref *r = jn_ref_of(o);
  if (at < 0 || at >= r->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "ref remove");
  int64_t old = r->addrs[at];
  for (int32_t i = at; i + 1 < r->n; i++) r->addrs[i] = r->addrs[i + 1];
  r->n--; return old;
}
void jc_jndi_reference_clear(int64_t o) { jn_ref_of(o)->n = 0; }
int64_t jc_jndi_reference_clone(int64_t o) {
  jn_ref *r = jn_ref_of(o);
  int64_t n = jn_new("javax/naming/Reference");
  jn_ref *c = jn_ref_of(n);
  c->class_name = r->class_name; c->factory = r->factory; c->factory_loc = r->factory_loc;
  for (int32_t i = 0; i < r->n; i++) jn_ref_push(c, r->addrs[i], c->n);
  return n;
}
int32_t jc_jndi_reference_hashCode(int64_t o) {
  jn_ref *r = jn_ref_of(o);
  int32_t h = r->class_name ? jc_str_hashCode(r->class_name) : 0;
  for (int32_t i = 0; i < r->n; i++) h += jc_jndi_refaddr_hashCode(r->addrs[i]) * (i + 1);
  return h;
}
int32_t jc_jndi_reference_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0 || !jn_class_is(b, "javax/naming/Reference")) return 0;
  jn_ref *x = jn_ref_of(a), *y = jn_ref_of(b);
  if (!jn_obj_eq(x->class_name, y->class_name)) return 0;
  if (x->n != y->n) return 0;
  for (int32_t i = 0; i < x->n; i++) if (!jc_jndi_refaddr_equals(x->addrs[i], y->addrs[i])) return 0;
  return 1;
}
int64_t jc_jndi_reference_toString(int64_t o) {
  jn_ref *r = jn_ref_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jn_str("Reference Class Name: "));
  if (r->class_name) jc_sb_append_str(sb, r->class_name);
  jc_sb_append_char(sb, '\n');
  for (int32_t i = 0; i < r->n; i++) {
    jc_sb_append_str(sb, jc_jndi_refaddr_toString(r->addrs[i]));
    jc_sb_append_char(sb, '\n');
  }
  return jc_sb_to_string(sb);
}
void jc_jndi_linkref_init(int64_t o, int64_t link) {
  int64_t cls = jn_str("javax.naming.LinkRef");
  jc_jndi_reference_init_full(o, cls, 0, 0, 0);
  int64_t addr = jn_new("javax/naming/StringRefAddr");
  jc_jndi_sref_init(addr, jn_str("LinkAddress"), link);
  jc_jndi_reference_add(o, addr);
}
int64_t jc_jndi_linkref_getLinkName(int64_t o) {
  int64_t a = jc_jndi_reference_get_s(o, jn_str("LinkAddress"));
  return a ? jc_jndi_refaddr_getContent(a) : 0;
}

/* --------------------------------------------------------------- attributes */

typedef struct jn_attr {
  int64_t id;
  int32_t ordered;
  int32_t n;
  int32_t cap;
  int32_t pad;
  int64_t *vals;
} jn_attr;

typedef struct jn_attrs {
  int32_t ignoreCase;
  int32_t n;
  int32_t cap;
  int32_t pad;
  int64_t *attrs;
} jn_attrs;

static jn_attr *jn_attr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_attr **slot = (jn_attr **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_attr *a = (jn_attr *)GC_MALLOC(sizeof(jn_attr)); memset(a, 0, sizeof *a); *slot = a;
  }
  return *slot;
}
static jn_attrs *jn_attrs_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_attrs **slot = (jn_attrs **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_attrs *a = (jn_attrs *)GC_MALLOC(sizeof(jn_attrs)); memset(a, 0, sizeof *a); *slot = a;
  }
  return *slot;
}
static void jn_attr_push(jn_attr *a, int64_t v, int32_t at) {
  if (at < 0 || at > a->n) at = a->n;
  if (a->n == a->cap) {
    int32_t nc = a->cap ? a->cap * 2 : 4;
    int64_t *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (a->n) memcpy(nv, a->vals, sizeof(int64_t) * (size_t)a->n);
    a->vals = nv; a->cap = nc;
  }
  for (int32_t i = a->n; i > at; i--) a->vals[i] = a->vals[i - 1];
  a->vals[at] = v; a->n++;
}
static int jn_id_eq(int64_t a, int64_t b, int ignoreCase) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return ignoreCase ? jc_str_equalsIgnoreCase(a, b) : jc_str_equals(a, b);
}
static int64_t jn_attr_new(int64_t id, int ordered) {
  int64_t o = jn_new("javax/naming/directory/BasicAttribute");
  jn_attr *a = jn_attr_of(o); a->id = id; a->ordered = ordered ? 1 : 0;
  return o;
}
void jc_jndi_battr_init(int64_t o, int64_t id) { jc_jndi_attr_clear(o); jn_attr *a = jn_attr_of(o); a->id = id; a->ordered = 0; }
void jc_jndi_battr_init_ord(int64_t o, int64_t id, int32_t ordered) { jc_jndi_attr_clear(o); jn_attr *a = jn_attr_of(o); a->id = id; a->ordered = ordered ? 1 : 0; }
void jc_jndi_battr_init_v(int64_t o, int64_t id, int64_t v) { jc_jndi_battr_init(o, id); jc_jndi_attr_add(o, v); }
void jc_jndi_battr_init_v_ord(int64_t o, int64_t id, int64_t v, int32_t ordered) { jc_jndi_battr_init_ord(o, id, ordered); jc_jndi_attr_add(o, v); }
int64_t jc_jndi_attr_getID(int64_t o) { return jn_attr_of(o)->id; }
int32_t jc_jndi_attr_size(int64_t o) { return jn_attr_of(o)->n; }
int32_t jc_jndi_attr_isOrdered(int64_t o) { return jn_attr_of(o)->ordered; }
int32_t jc_jndi_attr_contains(int64_t o, int64_t v) {
  jn_attr *a = jn_attr_of(o);
  for (int32_t i = 0; i < a->n; i++) if (jn_obj_eq(a->vals[i], v)) return 1;
  return 0;
}
int32_t jc_jndi_attr_add(int64_t o, int64_t v) {
  if (jc_jndi_attr_contains(o, v)) return 0;
  jn_attr_push(jn_attr_of(o), v, jn_attr_of(o)->n);
  return 1;
}
void jc_jndi_attr_add_at(int64_t o, int32_t at, int64_t v) { jn_attr_push(jn_attr_of(o), v, at); }
int32_t jc_jndi_attr_remove_obj(int64_t o, int64_t v) {
  jn_attr *a = jn_attr_of(o);
  for (int32_t i = 0; i < a->n; i++) if (jn_obj_eq(a->vals[i], v)) {
    for (int32_t j = i; j + 1 < a->n; j++) a->vals[j] = a->vals[j + 1];
    a->n--; return 1;
  }
  return 0;
}
int64_t jc_jndi_attr_remove_at(int64_t o, int32_t i) {
  jn_attr *a = jn_attr_of(o);
  if (i < 0 || i >= a->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "attr remove");
  int64_t v = a->vals[i];
  for (int32_t j = i; j + 1 < a->n; j++) a->vals[j] = a->vals[j + 1];
  a->n--; return v;
}
void jc_jndi_attr_clear(int64_t o) { jn_attr_of(o)->n = 0; }
int64_t jc_jndi_attr_get0(int64_t o) {
  jn_attr *a = jn_attr_of(o);
  if (a->n == 0) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "attr empty");
  return a->vals[0];
}
int64_t jc_jndi_attr_get(int64_t o, int32_t i) {
  jn_attr *a = jn_attr_of(o);
  if (i < 0 || i >= a->n) jn_throw("java/lang/ArrayIndexOutOfBoundsException", "attr get");
  return a->vals[i];
}
int64_t jc_jndi_attr_getAll(int64_t o) {
  jn_attr *a = jn_attr_of(o);
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int32_t i = 0; i < a->n; i++) jc_list_add(list, a->vals[i]);
  int64_t en = jn_new("jc/JndiEnum");
  *(int64_t *)((char *)(intptr_t)en + 8) = list;
  *(int32_t *)((char *)(intptr_t)en + 16) = 0;
  *(int32_t *)((char *)(intptr_t)en + 20) = 0;
  return en;
}
int32_t jc_jndi_attr_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0 || !jn_class_is(other, "javax/naming/directory/BasicAttribute")) return 0;
  jn_attr *a = jn_attr_of(o), *b = jn_attr_of(other);
  if (!jn_obj_eq(a->id, b->id) || a->n != b->n) return 0;
  for (int32_t i = 0; i < a->n; i++) if (!jn_obj_eq(a->vals[i], b->vals[i])) return 0;
  return 1;
}
int32_t jc_jndi_attr_hashCode(int64_t o) {
  jn_attr *a = jn_attr_of(o);
  int32_t h = a->id ? jc_str_hashCode(a->id) : 0;
  for (int32_t i = 0; i < a->n; i++) h += (int32_t)(i + 1) * (int32_t)(intptr_t)a->vals[i];
  return h;
}
int64_t jc_jndi_attr_toString(int64_t o) {
  jn_attr *a = jn_attr_of(o);
  int64_t sb = jc_sb_new();
  if (a->id) jc_sb_append_str(sb, a->id);
  jc_sb_append_char(sb, ':');
  for (int32_t i = 0; i < a->n; i++) {
    jc_sb_append_char(sb, ' ');
    if (a->vals[i]) jc_sb_append_obj(sb, a->vals[i]);
    if (i + 1 < a->n) jc_sb_append_char(sb, ',');
  }
  return jc_sb_to_string(sb);
}

void jc_jndi_battrs_init(int64_t o) { jn_attrs *a = jn_attrs_of(o); a->ignoreCase = 0; a->n = 0; }
void jc_jndi_battrs_init_ci(int64_t o, int32_t ci) { jc_jndi_battrs_init(o); jn_attrs_of(o)->ignoreCase = ci ? 1 : 0; }
void jc_jndi_battrs_init_ci_sv(int64_t o, int32_t ci, int64_t id, int64_t v) {
  jc_jndi_battrs_init_ci(o, ci); jc_jndi_attrs_put_sv(o, id, v);
}
static void jn_attrs_push(jn_attrs *a, int64_t attr) {
  if (a->n == a->cap) {
    int32_t nc = a->cap ? a->cap * 2 : 4;
    int64_t *na = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (a->n) memcpy(na, a->attrs, sizeof(int64_t) * (size_t)a->n);
    a->attrs = na; a->cap = nc;
  }
  a->attrs[a->n++] = attr;
}
int32_t jc_jndi_attrs_isCaseIgnored(int64_t o) { return jn_attrs_of(o)->ignoreCase; }
int32_t jc_jndi_attrs_size(int64_t o) { return jn_attrs_of(o)->n; }
int64_t jc_jndi_attrs_get(int64_t o, int64_t id) {
  jn_attrs *a = jn_attrs_of(o);
  for (int32_t i = 0; i < a->n; i++) {
    if (jn_id_eq(jn_attr_of(a->attrs[i])->id, id, a->ignoreCase)) return a->attrs[i];
  }
  return 0;
}
int64_t jc_jndi_attrs_getAll(int64_t o) {
  jn_attrs *a = jn_attrs_of(o);
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int32_t i = 0; i < a->n; i++) jc_list_add(list, a->attrs[i]);
  return jn_enum_from_list(list);
}
int64_t jc_jndi_attrs_getIDs(int64_t o) {
  jn_attrs *a = jn_attrs_of(o);
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int32_t i = 0; i < a->n; i++) {
    int64_t id = jn_attr_of(a->attrs[i])->id;
    if (id) jc_list_add(list, id);
  }
  return jn_enum_from_list(list);
}
int64_t jc_jndi_attrs_put_sv(int64_t o, int64_t id, int64_t val) {
  int64_t attr = jn_new("javax/naming/directory/BasicAttribute");
  jc_jndi_battr_init_v(attr, id, val);
  return jc_jndi_attrs_put_attr(o, attr);
}
int64_t jc_jndi_attrs_put_attr(int64_t o, int64_t attr) {
  if (attr == 0) jc_throw_null();
  jn_attrs *a = jn_attrs_of(o);
  int64_t id = jn_attr_of(attr)->id;
  for (int32_t i = 0; i < a->n; i++) {
    if (jn_id_eq(jn_attr_of(a->attrs[i])->id, id, a->ignoreCase)) {
      int64_t old = a->attrs[i]; a->attrs[i] = attr; return old;
    }
  }
  jn_attrs_push(a, attr);
  return 0;
}
int64_t jc_jndi_attrs_remove(int64_t o, int64_t id) {
  jn_attrs *a = jn_attrs_of(o);
  for (int32_t i = 0; i < a->n; i++) {
    if (jn_id_eq(jn_attr_of(a->attrs[i])->id, id, a->ignoreCase)) {
      int64_t old = a->attrs[i];
      for (int32_t j = i; j + 1 < a->n; j++) a->attrs[j] = a->attrs[j + 1];
      a->n--; return old;
    }
  }
  return 0;
}
void jc_jndi_attrs_clear(int64_t o) { jn_attrs_of(o)->n = 0; }
int64_t jc_jndi_attrs_clone(int64_t o) {
  jn_attrs *a = jn_attrs_of(o);
  int64_t n = jn_new("javax/naming/directory/BasicAttributes");
  jn_attrs *c = jn_attrs_of(n); c->ignoreCase = a->ignoreCase;
  for (int32_t i = 0; i < a->n; i++) {
    int64_t ao = jn_new("javax/naming/directory/BasicAttribute");
    jn_attr *sa = jn_attr_of(a->attrs[i]), *da = jn_attr_of(ao);
    da->id = sa->id; da->ordered = sa->ordered;
    for (int32_t j = 0; j < sa->n; j++) jn_attr_push(da, sa->vals[j], da->n);
    jn_attrs_push(c, ao);
  }
  return n;
}
int64_t jc_jndi_attrs_toString(int64_t o) {
  jn_attrs *a = jn_attrs_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < a->n; i++) {
    if (i) jc_sb_append_str(sb, jn_str(", "));
    int64_t id = jn_attr_of(a->attrs[i])->id;
    if (id) jc_sb_append_str(sb, id);
    jc_sb_append_char(sb, '=');
    jc_sb_append_str(sb, jc_jndi_attr_toString(a->attrs[i]));
  }
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}

/* SearchControls / ModificationItem / ResolveResult */
typedef struct jn_sc {
  int32_t scope;
  int32_t retObj;
  int64_t countLimit;
  int32_t timeLimit;
  int32_t deref;
  int64_t attrs;
} jn_sc;
static jn_sc *jn_sc_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_sc **slot = (jn_sc **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_sc *s = (jn_sc *)GC_MALLOC(sizeof(jn_sc)); memset(s, 0, sizeof *s);
    s->scope = 1; s->countLimit = 0; s->timeLimit = 0; *slot = s;
  }
  return *slot;
}
void jc_jndi_sc_init(int64_t o) { jn_sc *s = jn_sc_of(o); s->scope = 1; s->retObj = 0; s->countLimit = 0; s->timeLimit = 0; s->deref = 0; s->attrs = 0; }
int32_t jc_jndi_sc_getScope(int64_t o) { return jn_sc_of(o)->scope; }
void jc_jndi_sc_setScope(int64_t o, int32_t v) { jn_sc_of(o)->scope = v; }
int64_t jc_jndi_sc_getAttrs(int64_t o) { return jn_sc_of(o)->attrs; }
void jc_jndi_sc_setAttrs(int64_t o, int64_t a) { jn_sc_of(o)->attrs = a; }
int32_t jc_jndi_sc_getRetObj(int64_t o) { return jn_sc_of(o)->retObj; }
void jc_jndi_sc_setRetObj(int64_t o, int32_t v) { jn_sc_of(o)->retObj = v ? 1 : 0; }
int64_t jc_jndi_sc_getCountLimit(int64_t o) { return jn_sc_of(o)->countLimit; }
void jc_jndi_sc_setCountLimit(int64_t o, int64_t v) { jn_sc_of(o)->countLimit = v; }
int32_t jc_jndi_sc_getTimeLimit(int64_t o) { return jn_sc_of(o)->timeLimit; }
void jc_jndi_sc_setTimeLimit(int64_t o, int32_t v) { jn_sc_of(o)->timeLimit = v; }
int32_t jc_jndi_sc_getDeref(int64_t o) { return jn_sc_of(o)->deref; }
void jc_jndi_sc_setDeref(int64_t o, int32_t v) { jn_sc_of(o)->deref = v ? 1 : 0; }

typedef struct jn_mod { int32_t op; int32_t pad; int64_t attr; } jn_mod;
void jc_jndi_moditem_init(int64_t o, int32_t op, int64_t attr) {
  jn_mod *m = (jn_mod *)GC_MALLOC(sizeof(jn_mod)); m->op = op; m->attr = attr;
  *(void **)((char *)(intptr_t)o + 8) = m;
}
int32_t jc_jndi_moditem_getOp(int64_t o) { jn_mod *m = *(jn_mod **)((char *)(intptr_t)o + 8); return m ? m->op : 0; }
int64_t jc_jndi_moditem_getAttr(int64_t o) { jn_mod *m = *(jn_mod **)((char *)(intptr_t)o + 8); return m ? m->attr : 0; }

typedef struct jn_rr { int64_t obj, remName, resolvedObj, resolvedName; } jn_rr;
static jn_rr *jn_rr_of(int64_t o) {
  jn_rr **slot = (jn_rr **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) { jn_rr *r = (jn_rr *)GC_MALLOC(sizeof(jn_rr)); memset(r, 0, sizeof *r); *slot = r; }
  return *slot;
}
void jc_jndi_rr_init(int64_t o, int64_t obj, int64_t rem) { jn_rr *r = jn_rr_of(o); r->obj = obj; r->remName = rem; }
void jc_jndi_rr_init_full(int64_t o, int64_t obj, int64_t rem, int64_t robj, int64_t rname) {
  jn_rr *r = jn_rr_of(o); r->obj = obj; r->remName = rem; r->resolvedObj = robj; r->resolvedName = rname;
}
int64_t jc_jndi_rr_getResolvedObj(int64_t o) { return jn_rr_of(o)->resolvedObj ? jn_rr_of(o)->resolvedObj : jn_rr_of(o)->obj; }
int64_t jc_jndi_rr_getRemainingName(int64_t o) { return jn_rr_of(o)->remName; }
int64_t jc_jndi_rr_getResolvedName(int64_t o) { return jn_rr_of(o)->resolvedName; }
void jc_jndi_dsfres_init(int64_t o, int64_t state, int64_t attrs) {
  int64_t *p = (int64_t *)GC_MALLOC(sizeof(int64_t) * 2); p[0] = state; p[1] = attrs;
  *(void **)((char *)(intptr_t)o + 8) = p;
}

/* NamingException fields */
#define NE_OBJ 40
#define NE_RNAME 48
#define NE_REMNAME 56
#define NE_ROOT 64
#define NE_LINK_RESNAME 72
#define NE_LINK_REMNAME 80
#define NE_LINK_OBJ 88
#define NE_LINK_NAME 96
#define NE_ALT_NAME 72
#define NE_ALT_CTX 80
#define NE_ENV 88
#define NE_REMNEW 96

static void jn_exc_init_fields(int64_t o, int64_t msg, int64_t cause, int mode) {
  if (o == 0) jc_throw_null();
  if (mode == 0) jc_throwable_init(o, msg);
  else if (mode == 2) jc_throwable_init_cause_only(o, cause);
  else jc_throwable_init_cause(o, msg, cause);
}
void jc_jndi_exc_init0(int64_t o) { jn_exc_init_fields(o, 0, 0, 0); }
void jc_jndi_exc_init_msg(int64_t o, int64_t msg) { jn_exc_init_fields(o, msg, 0, 0); }
void jc_jndi_exc_init_cause(int64_t o, int64_t cause) { jn_exc_init_fields(o, 0, cause, 2); }
void jc_jndi_exc_init_msg_cause(int64_t o, int64_t msg, int64_t cause) { jn_exc_init_fields(o, msg, cause, 1); }
void jc_jndi_exc_init_name(int64_t o, int64_t name) {
  jn_exc_init_fields(o, 0, 0, 0); *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = name;
}
void jc_jndi_exc_init_msg_name(int64_t o, int64_t msg, int64_t name) {
  jn_exc_init_fields(o, msg, 0, 0); *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = name;
}
void jc_jndi_exc_init_msg_obj(int64_t o, int64_t msg, int64_t obj) {
  jn_exc_init_fields(o, msg, 0, 0); *(int64_t *)((char *)(intptr_t)o + NE_OBJ) = obj;
}
void jc_jndi_exc_init_msg_name_obj(int64_t o, int64_t msg, int64_t name, int64_t obj) {
  jn_exc_init_fields(o, msg, 0, 0);
  *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = name;
  *(int64_t *)((char *)(intptr_t)o + NE_OBJ) = obj;
}
int64_t jc_jndi_namingexc_getExplanation(int64_t o) { return jc_throwable_getMessage(o); }
int64_t jc_jndi_namingexc_getResolvedName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_RNAME); }
int64_t jc_jndi_namingexc_getRemainingName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_REMNAME); }
int64_t jc_jndi_namingexc_getResolvedObj(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_OBJ); }
void jc_jndi_namingexc_setResolvedName(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_RNAME) = v; }
void jc_jndi_namingexc_setRemainingName(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = v; }
void jc_jndi_namingexc_setResolvedObj(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_OBJ) = v; }
int64_t jc_jndi_namingexc_getRootCause(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_ROOT); }
void jc_jndi_namingexc_setRootCause(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_ROOT) = v; }
void jc_jndi_namingexc_appendRemainingName(int64_t o, int64_t n) {
  int64_t cur = *(int64_t *)((char *)(intptr_t)o + NE_REMNAME);
  if (!cur) { *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = n; return; }
  int64_t c = jc_jndi_name_clone(cur);
  jc_jndi_name_addAll(c, n);
  *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = c;
}
void jc_jndi_namingexc_appendRemainingComponent(int64_t o, int64_t c) {
  int64_t cur = *(int64_t *)((char *)(intptr_t)o + NE_REMNAME);
  int64_t n = cur ? jc_jndi_name_clone(cur) : jn_name_parse("", 1);
  jc_jndi_name_add(n, c);
  *(int64_t *)((char *)(intptr_t)o + NE_REMNAME) = n;
}
int64_t jc_jndi_namingexc_toString(int64_t o) {
  int64_t sb = jc_sb_new();
  jc_class *k = jc_class_of(o);
  const char *nm = k && k->name ? k->name : "javax/naming/NamingException";
  char buf[512]; size_t n = 0;
  for (const char *p = nm; *p && n + 1 < sizeof buf; p++) buf[n++] = *p == '/' ? '.' : *p;
  buf[n] = 0;
  jc_sb_append_str(sb, jn_str(buf));
  int64_t msg = jc_throwable_getMessage(o);
  if (msg) { jc_sb_append_str(sb, jn_str(": ")); jc_sb_append_str(sb, msg); }
  return jc_sb_to_string(sb);
}
int64_t jc_jndi_linkexc_getLinkName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_LINK_NAME); }
void jc_jndi_linkexc_setLinkName(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_LINK_NAME) = v; }
int64_t jc_jndi_linkexc_getResolvedObj(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_LINK_OBJ); }
int64_t jc_jndi_cpe_getAltName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_ALT_NAME); }
void jc_jndi_cpe_setAltName(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_ALT_NAME) = v; }
int64_t jc_jndi_cpe_getAltNameCtx(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_ALT_CTX); }
void jc_jndi_cpe_setAltNameCtx(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_ALT_CTX) = v; }
int64_t jc_jndi_cpe_getEnvironment(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_ENV); }
void jc_jndi_cpe_setEnvironment(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_ENV) = v; }
int64_t jc_jndi_cpe_getRemainingNewName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + NE_REMNEW); }
void jc_jndi_cpe_setRemainingNewName(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + NE_REMNEW) = v; }
int64_t jc_jndi_referral_getInfo(int64_t o) { (void)o; return 0; }
int32_t jc_jndi_referral_skip(int64_t o) { (void)o; return 0; }
void jc_jndi_referral_noop(int64_t o) { (void)o; }
int64_t jc_jndi_referral_getCtx(int64_t o) { (void)o; jn_throw("javax/naming/OperationNotSupportedException", "no referral"); return 0; }

/* ------------------------------------------------------------- enumerations */

static int64_t jn_enum_from_list(int64_t list) {
  int64_t en = jn_new("jc/JndiEnum");
  *(int64_t *)((char *)(intptr_t)en + 8) = list;
  *(int32_t *)((char *)(intptr_t)en + 16) = 0;
  *(int32_t *)((char *)(intptr_t)en + 20) = 0;
  return en;
}
static int64_t jn_enum_from_array(int64_t *vals, int32_t count) {
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int32_t i = 0; i < count; i++) jc_list_add(list, vals[i]);
  return jn_enum_from_list(list);
}
int32_t jc_jndi_enum_hasMore(int64_t o) {
  if (!o) jc_throw_null();
  int32_t closed = *(int32_t *)((char *)(intptr_t)o + 20);
  if (closed) return 0;
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t idx = *(int32_t *)((char *)(intptr_t)o + 16);
  return list && idx < jc_list_size(list);
}
int64_t jc_jndi_enum_next(int64_t o) {
  if (!o) jc_throw_null();
  int32_t closed = *(int32_t *)((char *)(intptr_t)o + 20);
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t idx = *(int32_t *)((char *)(intptr_t)o + 16);
  if (closed || !list || idx >= jc_list_size(list))
    jn_throw("java/util/NoSuchElementException", "no more elements");
  *(int32_t *)((char *)(intptr_t)o + 16) = idx + 1;
  return jc_list_get(list, idx);
}
void jc_jndi_enum_close(int64_t o) {
  if (o) *(int32_t *)((char *)(intptr_t)o + 20) = 1;
}

/* Forward declarations */
int64_t jc_jndi_attrs_toString(int64_t o);
int64_t jn_list_dir(int64_t ctx, int64_t name, int bindings);

/* --------------------------------------------------------- context / SPI */

int64_t jc_jndi_attrs_toString(int64_t o);
int64_t jn_enum_from_list(int64_t list);
int64_t jn_list_dir(int64_t ctx, int64_t name, int bindings);
static int64_t jn_ctx_lookup_str(int64_t self, int64_t name);
static int64_t jn_make_builtin_ctx(int kind, int64_t env, const char *provider_url);

enum { JN_KIND_NONE = 0, JN_KIND_RMI = 1, JN_KIND_DNS = 2, JN_KIND_LDAP = 3, JN_KIND_BUILTIN = 4 };

typedef struct jn_ctx {
  int64_t env;
  int64_t ctx;
  int32_t kind;
  int32_t closed;
  char *host;
  int32_t port;
  int32_t pad;
  char *base;
  char *scheme;
} jn_ctx;

static int64_t g_icf_builder;
static int64_t g_of_builder;

static int jn_is_jndi_ctx_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k && k->name && strcmp(k->name, "jc/JndiContext") == 0;
}
static int jn_is_initial_obj(int64_t o) {
  return o != 0 && jn_class_is(o, "javax/naming/InitialContext");
}

static jn_ctx *jn_ctx_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_ctx **slot = (jn_ctx **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_ctx *c = (jn_ctx *)GC_MALLOC(sizeof(jn_ctx));
    memset(c, 0, sizeof *c);
    c->env = jn_map_new();
    c->scheme = jn_dup("");
    *slot = c;
  }
  return *slot;
}

static const char *jn_scheme_of(int64_t s) {
  static char buf[32];
  char *p = jn_utf8(s);
  if (!p || !isalpha((unsigned char)p[0])) return NULL;
  size_t n = 0;
  while (p[n] && (isalnum((unsigned char)p[n]) || p[n] == '+' || p[n] == '-' || p[n] == '.')) n++;
  if (p[n] != ':' || n == 0 || n >= sizeof buf) return NULL;
  for (size_t i = 0; i < n; i++) buf[i] = (char)tolower((unsigned char)p[i]);
  buf[n] = 0;
  return buf;
}

static int jn_parse_scheme_url(const char *url, char *scheme, size_t scap,
                               char *host, size_t hcap, int *port, char **rest) {
  if (!url || !isalpha((unsigned char)url[0])) return 0;
  const char *p = url;
  size_t sn = 0;
  while (*p && (isalnum((unsigned char)*p) || *p == '+' || *p == '-' || *p == '.')) {
    if (sn + 1 < scap) scheme[sn++] = (char)tolower((unsigned char)*p);
    p++;
  }
  scheme[sn] = 0;
  if (*p != ':') return 0;
  p++;
  if (p[0] == '/' && p[1] == '/') {
    p += 2;
    const char *hs = p;
    if (*p == '[') {
      p++;
      while (*p && *p != ']') p++;
      if (*p == ']') p++;
    } else {
      while (*p && *p != ':' && *p != '/' && *p != '?' && *p != '#') p++;
    }
    size_t hn = (size_t)(p - hs);
    if (hn >= hcap) hn = hcap - 1;
    memcpy(host, hs, hn); host[hn] = 0;
    if (*p == ':') {
      p++;
      int v = 0; int any = 0;
      while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; any = 1; }
      if (any) *port = v;
    }
  } else {
    host[0] = 0;
  }
  if (*p == '/') p++;
  *rest = jn_dup(p);
  return 1;
}

static int64_t jn_norm_ctx_url(jn_ctx *c, const char *url, char *host, size_t hcap, int *port, char **rest, int *kind) {
  char scheme[32] = {0};
  if (!jn_parse_scheme_url(url, scheme, sizeof scheme, host, hcap, port, rest)) return 0;
  if (strcmp(scheme, "rmi") == 0) *kind = JN_KIND_RMI;
  else if (strcmp(scheme, "dns") == 0) *kind = JN_KIND_DNS;
  else if (strcmp(scheme, "ldap") == 0 || strcmp(scheme, "ldaps") == 0) *kind = JN_KIND_LDAP;
  else return 0;
  if (!host[0]) {
    if (*kind == JN_KIND_RMI) strcpy(host, "localhost");
    else if (*kind == JN_KIND_DNS) strcpy(host, "");
    else strcpy(host, "localhost");
  }
  if (*port == 0) {
    if (*kind == JN_KIND_RMI) *port = 1099;
    else if (*kind == JN_KIND_DNS) *port = 53;
    else *port = 389;
  }
  (void)c;
  return 1;
}

static int64_t jn_builtin_factory_kind(const char *cls) {
  if (!cls) return -1;
  if (strcmp(cls, "com.sun.jndi.rmi.registry.RegistryContextFactory") == 0 ||
      strcmp(cls, "com.sun.jndi.url.rmi.rmiURLContextFactory") == 0) return JN_KIND_RMI;
  if (strcmp(cls, "com.sun.jndi.dns.DnsContextFactory") == 0 ||
      strcmp(cls, "com.sun.jndi.url.dns.dnsURLContextFactory") == 0) return JN_KIND_DNS;
  if (strcmp(cls, "com.sun.jndi.ldap.LdapCtxFactory") == 0 ||
      strcmp(cls, "com.sun.jndi.url.ldap.ldapURLContextFactory") == 0) return JN_KIND_LDAP;
  return -1;
}

static int64_t jn_load_class(const char *name) {
  if (!name || !*name) return 0;
  char buf[512];
  size_t n = strlen(name);
  if (n + 1 >= sizeof buf) return 0;
  for (size_t i = 0; i <= n; i++) buf[i] = name[i] == '.' ? '/' : name[i];
  jc_class *k = jc_class_for_name(buf);
  if (k != NULL) return (int64_t)(intptr_t)k;
  k = jc_class_for_name(name);
  if (k != NULL) return (int64_t)(intptr_t)k;
  return 0;
}

static int64_t jn_new_instance(const char *clsname, const char *errcls) {
  int64_t kp = jn_load_class(clsname);
  if (!kp) {
    char msg[600]; snprintf(msg, sizeof msg, "%s", clsname ? clsname : "null");
    jn_throw(errcls ? errcls : "javax/naming/ConfigurationException", msg);
    return 0;
  }
  int64_t out = 0;
  if (!jc_reflect_new_instance_noarg((jc_class *)(intptr_t)kp, &out) || out == 0) {
    char msg[600]; snprintf(msg, sizeof msg, "cannot instantiate %s", clsname ? clsname : "null");
    jn_throw(errcls ? errcls : "javax/naming/ConfigurationException", msg);
    return 0;
  }
  return out;
}

static int64_t jn_make_builtin_ctx(int kind, int64_t env, const char *provider_url) {
  int64_t o = jn_new("jc/JndiContext");
  jn_ctx *c = jn_ctx_of(o);
  c->env = env ? jn_map_copy(env) : jn_map_new();
  c->kind = kind;
  const char *const scheme = kind == JN_KIND_RMI ? "rmi" : kind == JN_KIND_DNS ? "dns" :
                             kind == JN_KIND_LDAP ? "ldap" : "";
  c->scheme = jn_dup(scheme);
  if (provider_url && *provider_url) {
    char h[512] = {0}; int port = 0; char *rest = NULL;
    char s[32] = {0};
    if (jn_parse_scheme_url(provider_url, s, sizeof s, h, sizeof h, &port, &rest)) {
      if (h[0]) c->host = jn_dup(h);
      if (port) c->port = port;
      c->base = rest ? rest : jn_dup("");
    } else if (kind == JN_KIND_DNS) {
      c->base = jn_dup(provider_url);
    }
  }
  if (!c->host) c->host = jn_dup(kind == JN_KIND_RMI || kind == JN_KIND_LDAP ? "localhost" : "");
  if (!c->port) c->port = kind == JN_KIND_RMI ? 1099 : kind == JN_KIND_DNS ? 53 : kind == JN_KIND_LDAP ? 389 : 0;
  if (!c->base) c->base = jn_dup("");
  return o;
}

void jc_jndi_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jn_ctx *c = jn_ctx_of(o);
  c->env = jn_map_new(); c->ctx = 0; c->kind = JN_KIND_NONE; c->closed = 0;
}
void jc_jndi_init_lazy(int64_t o, int32_t lazy) {
  (void)lazy; jc_jndi_init(o);
}
void jc_jndi_init_env(int64_t o, int64_t env) {
  if (o == 0) jc_throw_null();
  jn_ctx *c = jn_ctx_of(o);
  c->env = env ? jn_map_copy(env) : jn_map_new();
  c->ctx = 0; c->kind = JN_KIND_NONE; c->closed = 0;
}
void jc_jndi_init_env_lazy(int64_t o, int64_t env, int32_t lazy) {
  (void)lazy; jc_jndi_init_env(o, env);
}
void jc_jndi_init_env_ctrls(int64_t o, int64_t env, int64_t ctrls) {
  (void)ctrls; jc_jndi_init_env(o, env);
}

static int64_t jn_new_jndi_context_from_env(int64_t env, int64_t factory) {
  int64_t prov = jn_env_get_any(env, "java.naming.provider.url");
  char *purl = prov ? jn_utf8(prov) : NULL;
  if (factory != 0) {
    char *fc = jn_utf8(factory);
    int64_t kind = jn_builtin_factory_kind(fc);
    if (kind >= 0) return jn_make_builtin_ctx((int)kind, env, purl);
  }
  if (purl && *purl) {
    char scheme[32] = {0}, host[512] = {0}; int port = 0; char *rest = NULL;
    if (jn_parse_scheme_url(purl, scheme, sizeof scheme, host, sizeof host, &port, &rest)) {
      if (strcmp(scheme, "rmi") == 0) return jn_make_builtin_ctx(JN_KIND_RMI, env, purl);
      if (strcmp(scheme, "dns") == 0) return jn_make_builtin_ctx(JN_KIND_DNS, env, purl);
      if (strcmp(scheme, "ldap") == 0 || strcmp(scheme, "ldaps") == 0)
        return jn_make_builtin_ctx(JN_KIND_LDAP, env, purl);
    }
  }
  if (factory != 0) {
    char *fc = jn_utf8(factory);
    if (fc && *fc) {
      int64_t fac = jn_new_instance(fc, "javax/naming/NoInitialContextException");
      if (fac == 0) return 0;
      int64_t args[1] = {env ? env : jn_map_new()};
      int64_t ctx = jn_call_obj(fac, "javax/naming/spi/InitialContextFactory",
          "getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;", 1, args, 1);
      if (ctx == 0) jn_throw("javax/naming/NoInitialContextException", "factory returned null context");
      return ctx;
    }
  }
  return 0;
}

static int64_t jn_resolve_default(int64_t self) {
  jn_ctx *c = jn_ctx_of(self);
  if (c->ctx != 0) return c->ctx;
  if (c->closed) jn_throw("javax/naming/NamingException", "context is closed");
  int64_t env = c->env ? c->env : jn_map_new();
  if (g_icf_builder != 0) {
    int64_t args[1] = {env};
    int64_t fac = jn_call_obj(g_icf_builder, "javax/naming/spi/InitialContextFactoryBuilder",
        "createInitialContextFactory", "(Ljava/util/Hashtable;)Ljavax/naming/spi/InitialContextFactory;", 1, args, 1);
    if (fac != 0) {
      int64_t ctx = jn_call_obj(fac, "javax/naming/spi/InitialContextFactory",
          "getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;", 1, args, 1);
      c->ctx = ctx;
      return ctx;
    }
  }
  int64_t factory = jn_env_get_any(env, "java.naming.factory.initial");
  int64_t ctx = jn_new_jndi_context_from_env(env, factory);
  if (ctx == 0) {
    jn_throw("javax/naming/NoInitialContextException",
             "Need to specify class name in environment or system property: java.naming.factory.initial");
  }
  c->ctx = ctx;
  return ctx;
}

static int64_t jn_url_context(const char *scheme, int64_t env) {
  int depth = 0;
  (void)depth;
  if (strcmp(scheme, "rmi") == 0) {
    int64_t pv = jn_env_get_any(env, "java.naming.provider.url");
    return jn_make_builtin_ctx(JN_KIND_RMI, env, pv ? jn_utf8(pv) : NULL);
  }
  if (strcmp(scheme, "dns") == 0) {
    int64_t pv = jn_env_get_any(env, "java.naming.dns.url");
    if (!pv) pv = jn_env_get_any(env, "java.naming.provider.url");
    return jn_make_builtin_ctx(JN_KIND_DNS, env, pv ? jn_utf8(pv) : NULL);
  }
  if (strcmp(scheme, "ldap") == 0 || strcmp(scheme, "ldaps") == 0) {
    int64_t pv = jn_env_get_any(env, "java.naming.provider.url");
    return jn_make_builtin_ctx(JN_KIND_LDAP, env, pv ? jn_utf8(pv) : NULL);
  }
  int64_t pk = jn_env_get_any(env, "java.naming.factory.url.pkgs");
  char *pkgs = pk ? jn_utf8(pk) : jn_dup("com.sun.jndi.url");
  char *save = pkgs;
  while (pkgs && *pkgs) {
    char *colon = strchr(pkgs, ':');
    if (colon) *colon = 0;
    char cls[512];
    snprintf(cls, sizeof cls, "%s.%s.%sURLContextFactory", pkgs, scheme, scheme);
    int64_t kp = jn_load_class(cls);
    if (kp) {
      int64_t fac = jn_new_instance(cls, "javax/naming/NoInitialContextException");
      if (fac) {
        int64_t args[4] = {0, 0, 0, env};
        int64_t ctx = jn_call_obj(fac, "javax/naming/spi/ObjectFactory", "getObjectInstance",
            "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;",
            4, args, 1);
        if (ctx) return ctx;
      }
    }
    if (!colon) break;
    pkgs = colon + 1;
  }
  (void)save;
  return 0;
}

static int jn_has_url_scheme(int64_t name) {
  if (name == 0) return 0;
  const char *sc = jn_scheme_of(name);
  return sc != NULL;
}

int64_t jc_jndi_getInitialContext(int64_t env) {
  if (!env) env = jn_map_new();
  if (g_icf_builder != 0) {
    int64_t args[1] = {env};
    int64_t fac = jn_call_obj(g_icf_builder, "javax/naming/spi/InitialContextFactoryBuilder",
        "createInitialContextFactory", "(Ljava/util/Hashtable;)Ljavax/naming/spi/InitialContextFactory;", 1, args, 1);
    if (fac) return jn_call_obj(fac, "javax/naming/spi/InitialContextFactory",
        "getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;", 1, args, 1);
  }
  int64_t factory = jn_env_get_any(env, "java.naming.factory.initial");
  int64_t ctx = jn_new_jndi_context_from_env(env, factory);
  if (ctx == 0) jn_throw("javax/naming/NoInitialContextException",
      "Need to specify class name in environment or system property: java.naming.factory.initial");
  return ctx;
}
int64_t jc_jndi_getURLContext(int64_t scheme, int64_t env) {
  if (!scheme) jc_throw_null();
  return jn_url_context(jn_utf8(scheme), env ? env : jn_map_new());
}
void jc_jndi_setICFBuilder(int64_t b) {
  if (g_icf_builder != 0) jn_throw("java/lang/IllegalStateException", "builder already set");
  g_icf_builder = b;
}
int64_t jc_jndi_getICFBuilder(void) { return g_icf_builder; }
void jc_jndi_setOFBuilder(int64_t b) {
  if (g_of_builder != 0) jn_throw("java/lang/IllegalStateException", "builder already set");
  g_of_builder = b;
}
int64_t jc_jndi_getOFBuilder(void) { return g_of_builder; }

static int64_t jn_factory_object(int64_t obj, int64_t name, int64_t ctx, int64_t env, int64_t attrs, int is_dir) {
  if (obj == 0) return 0;
  int64_t ref = obj;
  if (jn_class_is(obj, "javax/naming/Referenceable")) {
    int64_t args0[1] = {obj};
    int64_t r = jn_call_obj(obj, "javax/naming/Referenceable", "getReference",
        "()Ljavax/naming/Reference;", 0, args0, 1);
    if (r != 0) ref = r;
  }
  if (!jn_class_is(ref, "javax/naming/Reference") && !jn_class_is(ref, "javax/naming/LinkRef")) return obj;
  if (g_of_builder != 0) {
    int64_t bargs[2] = {ref, env};
    int64_t fac = jn_call_obj(g_of_builder, "javax/naming/spi/ObjectFactoryBuilder",
        "createObjectFactory", "(Ljava/lang/Object;Ljava/util/Hashtable;)Ljavax/naming/spi/ObjectFactory;",
        2, bargs, 1);
    if (fac != 0) {
      int64_t args4[4] = {ref, name, ctx, env};
      int64_t res = jn_call_obj(fac,
          is_dir ? "javax/naming/spi/DirObjectFactory" : "javax/naming/spi/ObjectFactory",
          "getObjectInstance",
          "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;",
          4, args4, 1);
      if (res != 0) return res;
    }
  }
  int64_t factory_classes = jn_env_get_any(env, "java.naming.factory.object");
  char *list = factory_classes ? jn_utf8(factory_classes) : NULL;
  if (list && *list) {
    char *p = list;
    while (*p) {
      char *colon = strchr(p, ':');
      if (colon) *colon = 0;
      if (*p) {
        int64_t fac = jn_new_instance(p, "javax/naming/NamingException");
        if (fac) {
          int64_t args4[4] = {ref, name, ctx, env};
          int64_t res = jn_call_obj(fac,
              is_dir ? "javax/naming/spi/DirObjectFactory" : "javax/naming/spi/ObjectFactory",
              "getObjectInstance",
              "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;",
              4, args4, 1);
          if (res != 0) return res;
        }
      }
      if (!colon) break;
      p = colon + 1;
    }
  }
  int64_t fac_class = jc_jndi_reference_getFactoryClassName(ref);
  if (fac_class == 0) {
    int64_t fa = jc_jndi_reference_get_s(ref, jn_str("factory"));
    if (fa) fac_class = jc_jndi_refaddr_getContent(fa);
  }
  if (fac_class != 0) {
    char *fc = jn_utf8(fac_class);
    if (fc && *fc) {
      int64_t fac = jn_new_instance(fc, "javax/naming/NamingException");
      if (fac) {
        int64_t res = 0;
        if (is_dir && attrs != 0) {
          int64_t args5[5] = {ref, name, ctx, env, attrs};
          res = jn_call_obj(fac, "javax/naming/spi/DirObjectFactory", "getObjectInstance",
              "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljava/lang/Object;",
              5, args5, 1);
        }
        if (res == 0) {
          int64_t args4[4] = {ref, name, ctx, env};
          res = jn_call_obj(fac, "javax/naming/spi/ObjectFactory", "getObjectInstance",
              "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;",
              4, args4, 1);
        }
        if (res != 0) return res;
      }
    }
  }
  return ref;
}

int64_t jc_jndi_getObjectInstance(int64_t obj, int64_t name, int64_t ctx, int64_t env) {
  return jn_factory_object(obj, name, ctx, env, 0, 0);
}
int64_t jc_jndi_dir_getObjectInstance(int64_t obj, int64_t name, int64_t ctx, int64_t env, int64_t attrs) {
  return jn_factory_object(obj, name, ctx, env, attrs, 1);
}
int64_t jc_jndi_getStateToBind(int64_t obj, int64_t name, int64_t ctx, int64_t env) {
  (void)obj; (void)name; (void)ctx;
  int64_t factories = jn_env_get_any(env, "java.naming.factory.state");
  char *list = factories ? jn_utf8(factories) : NULL;
  if (!list || !*list) return 0;
  char *p = list;
  while (*p) {
    char *colon = strchr(p, ':');
    if (colon) *colon = 0;
    if (*p) {
      int64_t fac = jn_new_instance(p, "javax/naming/NamingException");
      if (fac) {
        int64_t args[4] = {obj, name, ctx, env};
        int64_t res = jn_call_obj(fac, "javax/naming/spi/StateFactory", "getStateToBind",
            "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljavax/naming/spi/State;",
            4, args, 1);
        if (res) return res;
      }
    }
    if (!colon) break;
    p = colon + 1;
  }
  return 0;
}
int64_t jc_jndi_dir_getStateToBind(int64_t obj, int64_t name, int64_t ctx, int64_t env, int64_t attrs) {
  (void)obj; (void)name; (void)ctx; (void)attrs;
  int64_t factories = jn_env_get_any(env, "java.naming.factory.state");
  char *list = factories ? jn_utf8(factories) : NULL;
  if (!list || !*list) return 0;
  char *p = list;
  while (*p) {
    char *colon = strchr(p, ':');
    if (colon) *colon = 0;
    if (*p) {
      int64_t fac = jn_new_instance(p, "javax/naming/NamingException");
      if (fac) {
        int64_t args[5] = {obj, name, ctx, env, attrs};
        int64_t res = jn_call_obj(fac, "javax/naming/spi/DirStateFactory", "getStateToBind",
            "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljavax/naming/spi/DirStateFactory$Result;",
            5, args, 1);
        if (res) return res;
      }
    }
    if (!colon) break;
    p = colon + 1;
  }
  return 0;
}

/* ----------------------------------------------------------- string lists */

typedef struct jn_strs { char **v; int n, cap; } jn_strs;
static void jn_strs_add_n(jn_strs *s, const char *p, size_t n) {
  if (s->n == s->cap) {
    int nc = s->cap ? s->cap * 2 : 8;
    char **nv = (char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
    if (s->n > 0) memcpy(nv, s->v, sizeof(char *) * (size_t)s->n);
    s->v = nv; s->cap = nc;
  }
  s->v[s->n++] = jn_dup_n(p, n);
}
static void jn_strs_add(jn_strs *s, const char *p) { jn_strs_add_n(s, p ? p : "", p ? strlen(p) : 0); }

/* --------------------------------------------------------------- DNS client */

static int jn_dns_read_name(const uint8_t *buf, int len, int off, int *next, char *out, size_t cap) {
  int pos = off, olen = 0, jumped = 0, guard = 0;
  while (pos < len && guard++ < 128) {
    uint8_t l = buf[pos];
    if (l == 0) {
      pos++;
      if (!jumped && next) *next = pos;
      out[olen] = 0;
      return 1;
    }
    if ((l & 0xC0) == 0xC0) {
      if (pos + 1 >= len) return 0;
      int ptr = ((l & 0x3F) << 8) | buf[pos + 1];
      if (!jumped && next) *next = pos + 2;
      jumped = 1;
      pos = ptr;
      continue;
    }
    if (l & 0xC0) return 0;
    pos++;
    if (pos + l > len) return 0;
    if (olen > 0 && olen + 1 < (int)cap) out[olen++] = '.';
    for (int i = 0; i < l; i++) {
      if (olen + 1 < (int)cap) out[olen++] = (char)buf[pos + i];
    }
    pos += l;
  }
  return 0;
}

static void jn_dns_put_name(uint8_t *buf, int *pos, const char *name) {
  const char *p = name;
  while (*p) {
    while (*p == '.') p++;
    const char *start = p;
    while (*p && *p != '.') p++;
    int l = (int)(p - start);
    if (l <= 0) break;
    if (l > 63) l = 63;
    buf[(*pos)++] = (uint8_t)l;
    memcpy(buf + *pos, start, (size_t)l);
    *pos += l;
  }
  buf[(*pos)++] = 0;
}

static int jn_dns_qtype(const char *type) {
  if (!type) return 1;
  if (strcasecmp(type, "A") == 0) return 1;
  if (strcasecmp(type, "NS") == 0) return 2;
  if (strcasecmp(type, "CNAME") == 0) return 5;
  if (strcasecmp(type, "PTR") == 0) return 12;
  if (strcasecmp(type, "MX") == 0) return 15;
  if (strcasecmp(type, "TXT") == 0) return 16;
  if (strcasecmp(type, "AAAA") == 0) return 28;
  if (strcasecmp(type, "SRV") == 0) return 33;
  if (strcasecmp(type, "ANY") == 0 || strcasecmp(type, "*") == 0) return 255;
  return 1;
}

static void jn_dns_server(char *server, size_t cap, int *port) {
  *port = 53;
  server[0] = 0;
#ifndef _WIN32
  FILE *f = fopen("/etc/resolv.conf", "r");
  if (f) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      char *p = line;
      while (*p == ' ' || *p == '\t') p++;
      if (strncmp(p, "nameserver", 10) == 0) {
        p += 10;
        while (*p == ' ' || *p == '\t') p++;
        int n = 0;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && (size_t)n + 1 < cap)
          server[n++] = *p++;
        server[n] = 0;
        if (n > 0) break;
      }
    }
    fclose(f);
  }
#endif
  if (!server[0]) snprintf(server, cap, "127.0.0.1");
}

typedef struct { uint8_t *buf; int len, cap; } jbuf;
static void jb_reserve(jbuf *b, int extra) {
  if (b->len + extra <= b->cap) return;
  int nc = b->cap ? b->cap * 2 : 256;
  while (nc < b->len + extra) nc *= 2;
  uint8_t *nb = (uint8_t *)GC_MALLOC((size_t)nc);
  if (b->len > 0) memcpy(nb, b->buf, (size_t)b->len);
  b->buf = nb; b->cap = nc;
}
static void jb_put(jbuf *b, const void *p, int n) {
  if (n <= 0) return;
  jb_reserve(b, n);
  memcpy(b->buf + b->len, p, (size_t)n);
  b->len += n;
}
static void jb_u8(jbuf *b, uint32_t v) { uint8_t x = (uint8_t)v; jb_put(b, &x, 1); }
static void jb_u16(jbuf *b, uint32_t v) { uint8_t x[2] = {(uint8_t)(v >> 8), (uint8_t)v}; jb_put(b, x, 2); }
static void jb_u32(jbuf *b, uint32_t v) { uint8_t x[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v}; jb_put(b, x, 4); }
static void jb_ber_len(jbuf *b, int len) {
  if (len < 0x80) { jb_u8(b, (uint32_t)len); return; }
  uint8_t tmp[4]; int n = 0; int v = len;
  while (v > 0) { tmp[n++] = (uint8_t)v; v >>= 8; }
  jb_u8(b, (uint32_t)(0x80 | n));
  for (int i = n - 1; i >= 0; i--) jb_u8(b, tmp[i]);
}
static void jb_tlv(jbuf *b, int tag, const uint8_t *data, int len) {
  jb_u8(b, (uint32_t)tag); jb_ber_len(b, len); jb_put(b, data, len);
}
static void jb_tlv_buf(jbuf *b, int tag, jbuf *inner) {
  jb_u8(b, (uint32_t)tag); jb_ber_len(b, inner->len); jb_put(b, inner->buf, inner->len);
}
static void jb_int_content(jbuf *b, int v) {
  uint8_t tmp[4]; int n = 0;
  if (v == 0) { jb_u8(b, 0); return; }
  while (v > 0) { tmp[n++] = (uint8_t)v; v >>= 8; }
  for (int i = n - 1; i >= 0; i--) jb_u8(b, tmp[i]);
}
static void jb_int_tlv(jbuf *b, int tag, int v) {
  jbuf inner = {0}; jb_int_content(&inner, v); jb_tlv_buf(b, tag, &inner);
}
static void jb_str_tlv(jbuf *b, int tag, const char *s) {
  jb_tlv(b, tag, (const uint8_t *)(s ? s : ""), (int)(s ? strlen(s) : 0));
}

static int jn_dns_exchange(const char *server, int port, const char *qname, int qtype,
                           int *id_out, uint8_t *resp, int rcap) {
  struct sockaddr_storage ss; socklen_t sl = 0;
  memset(&ss, 0, sizeof ss);
  struct sockaddr_in *a4 = (struct sockaddr_in *)&ss;
  a4->sin_family = AF_INET;
  a4->sin_port = htons((uint16_t)port);
  if (inet_pton(AF_INET, server, &a4->sin_addr) != 1) {
    struct addrinfo hints; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    struct addrinfo *res = NULL;
    char pbuf[16]; snprintf(pbuf, sizeof pbuf, "%d", port);
    if (getaddrinfo(server, pbuf, &hints, &res) != 0 || res == NULL) return -1;
    memcpy(&ss, res->ai_addr, res->ai_addrlen); sl = (socklen_t)res->ai_addrlen;
    freeaddrinfo(res);
  } else {
    sl = sizeof(struct sockaddr_in);
  }
  int fd = (int)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) return -1;
  int timeout = 2000;
#ifdef _WIN32
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
#else
  struct timeval tv; tv.tv_sec = 2; tv.tv_usec = 0;
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
  int id = (int)((time(NULL) * 1103515245u + 12345u) & 0xFFFF);
  uint8_t q[600]; int qn = 0;
  q[qn++] = (uint8_t)(id >> 8); q[qn++] = (uint8_t)id;
  q[qn++] = 0x01; q[qn++] = 0x00;
  q[qn++] = 0; q[qn++] = 1; q[qn++] = 0; q[qn++] = 0;
  q[qn++] = 0; q[qn++] = 0; q[qn++] = 0; q[qn++] = 0;
  jn_dns_put_name(q, &qn, qname);
  q[qn++] = (uint8_t)(qtype >> 8); q[qn++] = (uint8_t)qtype;
  q[qn++] = 0; q[qn++] = 1;
  int sent = (int)sendto(fd, (const char *)q, qn, 0, (struct sockaddr *)&ss, sl);
  if (sent < 0) { JC_SOCK_CLOSE(fd); return -1; }
  int n = (int)recvfrom(fd, (char *)resp, rcap, 0, NULL, NULL);
  JC_SOCK_CLOSE(fd);
  if (n < 12) return -1;
  if (((resp[0] << 8) | resp[1]) != id) return -1;
  if (id_out) *id_out = id;
  return n;
}

static int jn_dns_skip_question(const uint8_t *buf, int len, int off) {
  char tmp[512]; int next = off;
  for (int i = 0; i < 4 && off < len; i++) {
    if (!jn_dns_read_name(buf, len, off, &next, tmp, sizeof tmp)) return len;
    off = next;
    if (off + 4 > len) return len;
    off += 4;
  }
  return off;
}

static void jn_dns_parse_answers(const uint8_t *buf, int len, int qend, jn_strs *out) {
  if (qend + 0 > len) return;
  int qd = (buf[4] << 8) | buf[5];
  int an = (buf[6] << 8) | buf[7];
  int off = 12;
  char tmp[1024];
  for (int i = 0; i < qd; i++) {
    int next = off;
    if (!jn_dns_read_name(buf, len, off, &next, tmp, sizeof tmp)) return;
    off = next + 4;
    if (off > len) return;
  }
  (void)qend;
  for (int i = 0; i < an && off + 10 <= len; i++) {
    int next = off;
    if (!jn_dns_read_name(buf, len, off, &next, tmp, sizeof tmp)) return;
    off = next;
    if (off + 10 > len) return;
    int type = (buf[off] << 8) | buf[off + 1];
    int rdlen = (buf[off + 8] << 8) | buf[off + 9];
    off += 10;
    if (off + rdlen > len) return;
    const uint8_t *rd = buf + off;
    if (type == 1 && rdlen >= 4) {
      char ip[64]; inet_ntop(AF_INET, rd, ip, sizeof ip);
      jn_strs_add(out, ip);
    } else if (type == 28 && rdlen >= 16) {
      char ip[128]; inet_ntop(AF_INET6, rd, ip, sizeof ip);
      jn_strs_add(out, ip);
    } else if (type == 5 || type == 2 || type == 12) {
      int nn = 0;
      if (jn_dns_read_name(buf, len, off, &nn, tmp, sizeof tmp)) jn_strs_add(out, tmp);
    } else if (type == 15 && rdlen >= 3) {
      int pref = (rd[0] << 8) | rd[1];
      int nn = 0;
      if (jn_dns_read_name(buf, len, off + 2, &nn, tmp, sizeof tmp)) {
        char line[1200]; snprintf(line, sizeof line, "%d %s", pref, tmp);
        jn_strs_add(out, line);
      }
    } else if (type == 16) {
      jn_strs s = {0}; int p = 0;
      while (p < rdlen) {
        int l = rd[p++];
        if (p + l > rdlen) break;
        jn_strs_add_n(&s, (const char *)(rd + p), (size_t)l);
        p += l;
      }
      int64_t sb = jc_sb_new();
      for (int k = 0; k < s.n; k++) {
        if (k) jc_sb_append_char(sb, ' ');
        jc_sb_append_str(sb, jn_str(s.v[k]));
      }
      int64_t txt = jc_sb_to_string(sb);
      jn_strs_add(out, jn_utf8(txt));
    } else if (type == 33 && rdlen >= 6) {
      int port = (rd[4] << 8) | rd[5];
      int nn = 0;
      if (jn_dns_read_name(buf, len, off + 6, &nn, tmp, sizeof tmp)) {
        char line[1200]; snprintf(line, sizeof line, "%d %d %d %s", (rd[0] << 8) | rd[1], (rd[2] << 8) | rd[3], port, tmp);
        jn_strs_add(out, line);
      }
    }
    off += rdlen;
  }
}

static int jn_dns_query(const char *server, int port, const char *name, const char *type, jn_strs *out) {
  char qname[512];
  if (type && strcasecmp(type, "PTR") == 0) {
    unsigned a, b, c, d;
    if (sscanf(name, "%u.%u.%u.%u", &a, &b, &c, &d) == 4)
      snprintf(qname, sizeof qname, "%u.%u.%u.%u.in-addr.arpa", d, c, b, a);
    else snprintf(qname, sizeof qname, "%s", name);
  } else snprintf(qname, sizeof qname, "%s", name);
  if (strcasecmp(qname, "localhost") == 0 && type) {
    if (strcasecmp(type, "A") == 0) { jn_strs_add(out, "127.0.0.1"); return 0; }
    if (strcasecmp(type, "AAAA") == 0) { jn_strs_add(out, "::1"); return 0; }
  }
  uint8_t resp[8192];
  int id = 0;
  int n = jn_dns_exchange(server, port, qname, jn_dns_qtype(type), &id, resp, (int)sizeof resp);
  if (n < 12) return -1;
  int rcode = resp[3] & 0x0F;
  if (rcode != 0) return -2;
  int qend = jn_dns_skip_question(resp, n, 12);
  jn_dns_parse_answers(resp, n, qend, out);
  return 0;
}

/* ------------------------------------------------------------- LDAP client */

typedef struct { uint8_t *p; int len, cap; } jb2;
static void jb2_reserve(jb2 *b, int extra) {
  if (b->len + extra <= b->cap) return;
  int nc = b->cap ? b->cap * 2 : 256;
  while (nc < b->len + extra) nc *= 2;
  uint8_t *np = (uint8_t *)GC_MALLOC((size_t)nc);
  if (b->len) memcpy(np, b->p, (size_t)b->len);
  b->p = np; b->cap = nc;
}
static void jb2_put(jb2 *b, const void *p, int n) { if (n <= 0) return; jb2_reserve(b, n); memcpy(b->p + b->len, p, (size_t)n); b->len += n; }
static void jb2_u8(jb2 *b, uint32_t v) { uint8_t x = (uint8_t)v; jb2_put(b, &x, 1); }
static void jb2_len(jb2 *b, int len) {
  if (len < 0x80) { jb2_u8(b, (uint32_t)len); return; }
  uint8_t tmp[4]; int n = 0; int v = len;
  while (v > 0) { tmp[n++] = (uint8_t)v; v >>= 8; }
  jb2_u8(b, (uint32_t)(0x80 | n));
  for (int i = n - 1; i >= 0; i--) jb2_u8(b, tmp[i]);
}
static void jb2_tlv(jb2 *b, int tag, const void *p, int n) { jb2_u8(b, (uint32_t)tag); jb2_len(b, n); jb2_put(b, p, n); }
static void jb2_seq(jb2 *b, int tag, jb2 *inner) { jb2_u8(b, (uint32_t)tag); jb2_len(b, inner->len); jb2_put(b, inner->p, inner->len); }
static void jb2_int(jb2 *b, int tag, int v) {
  uint8_t tmp[4]; int n = 0;
  if (v < 0) { tmp[0] = (uint8_t)v; n = 1; }
  else if (v == 0) { tmp[0] = 0; n = 1; }
  else { int x = v; while (x > 0) { tmp[n++] = (uint8_t)x; x >>= 8; } }
  uint8_t rev[4];
  for (int i = 0; i < n; i++) rev[i] = tmp[n - 1 - i];
  if (n > 0 && (rev[0] & 0x80)) { uint8_t z[5]; z[0] = 0; memcpy(z + 1, rev, (size_t)n); jb2_tlv(b, tag, z, n + 1); }
  else jb2_tlv(b, tag, rev, n);
}
static void jb2_oct(jb2 *b, int tag, const char *s) { jb2_tlv(b, tag, s ? s : "", (int)(s ? strlen(s) : 0)); }

static int jn_ber_len_at(const uint8_t *p, int len, int off, int *out_len, int *out_hdr) {
  if (off >= len) return 0;
  uint8_t l = p[off];
  if (!(l & 0x80)) { *out_len = l; *out_hdr = 1; return 1; }
  int n = l & 0x7F;
  if (n == 0 || n > 4 || off + 1 + n > len) return 0;
  int v = 0;
  for (int i = 0; i < n; i++) v = (v << 8) | p[off + 1 + i];
  *out_len = v; *out_hdr = 1 + n;
  return 1;
}
static int jn_ber_int(const uint8_t *p, int n) {
  int v = 0;
  for (int i = 0; i < n; i++) v = (v << 8) | p[i];
  return v;
}

static int jn_ber_get(const uint8_t *p, int len, int *pos, int *tag, int *voff, int *vlen) {
  if (*pos >= len) return 0;
  int t = p[*pos];
  int l = 0, h = 0;
  if (!jn_ber_len_at(p, len, *pos + 1, &l, &h)) return 0;
  int vo = *pos + 1 + h;
  if (vo + l > len) return 0;
  *tag = t; *voff = vo; *vlen = l; *pos = vo + l;
  return 1;
}

static int jn_ldap_write(int fd, const uint8_t *p, int n) {
  int done = 0;
  while (done < n) {
    int w = jc_net_write_fd(fd, p + done, n - done);
    if (w <= 0) return -1;
    done += w;
  }
  return done;
}
static int jn_ldap_read_frame(int fd, jbuf *out) {
  out->len = 0;
  uint8_t hdr[2]; int got = 0;
  while (got < 2) {
    int r = jc_net_read_fd(fd, hdr + got, 2 - got);
    if (r <= 0) return -1;
    got += r;
  }
  jb_put(out, hdr, 2);
  int total = hdr[1];
  if (hdr[1] & 0x80) {
    int n = hdr[1] & 0x7F; if (n > 3) return -1;
    uint8_t lb[4]; got = 0;
    while (got < n) { int r = jc_net_read_fd(fd, lb + got, n - got); if (r <= 0) return -1; got += r; }
    jb_put(out, lb, n);
    total = jn_ber_int(lb, n);
  }
  if (total < 0 || total > 16 * 1024 * 1024) return -1;
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)total + 1);
  got = 0;
  while (got < total) { int r = jc_net_read_fd(fd, tmp + got, total - got); if (r <= 0) return -1; got += r; }
  jb_put(out, tmp, total);
  return total;
}
static int jn_ldap_connect(const char *host, int port) {
  int fd = jc_net_connect(host && *host ? host : "localhost", port > 0 ? port : 389);
  if (fd < 0) jn_throw("javax/naming/CommunicationException", "LDAP connect failed");
  return fd;
}

static void jn_ldap_bind(int fd, int64_t env) {
  int64_t pv = jn_env_get_any(env, "java.naming.security.principal");
  int64_t cv = jn_env_get_any(env, "java.naming.security.credentials");
  char *principal = pv ? jn_utf8(pv) : jn_dup("");
  char *cred = cv ? jn_utf8(cv) : jn_dup("");
  jb2 body = {0}, req = {0};
  jb2_int(&req, 0x02, 3);
  jb2_oct(&req, 0x04, principal);
  jb2_oct(&req, 0x80, cred);
  jb2_seq(&body, 0x60, &req);
  jb2 msg = {0};
  jb2_int(&msg, 0x02, 1);
  jb2_put(&msg, body.p, body.len);
  jb2 out = {0};
  jb2_tlv(&out, 0x30, msg.p, msg.len);
  /* send complete TLV */
  if (jn_ldap_write(fd, out.p, out.len) < 0) { JC_SOCK_CLOSE(fd); jn_throw("javax/naming/CommunicationException", "LDAP bind write failed"); }
  jbuf resp = {0};
  if (jn_ldap_read_frame(fd, &resp) < 0) { JC_SOCK_CLOSE(fd); jn_throw("javax/naming/CommunicationException", "LDAP bind read failed"); }
  int pos = 0, tag = 0, vo = 0, vl = 0;
  if (!jn_ber_get(resp.buf, resp.len, &pos, &tag, &vo, &vl) || tag != 0x30) { JC_SOCK_CLOSE(fd); return; }
  int inner = vo, iend = vo + vl;
  if (!jn_ber_get(resp.buf, iend, &inner, &tag, &vo, &vl) || tag != 0x02) { JC_SOCK_CLOSE(fd); return; }
  if (!jn_ber_get(resp.buf, iend, &inner, &tag, &vo, &vl) || tag != 0x61) { JC_SOCK_CLOSE(fd); return; }
  int bpos = vo, bend = vo + vl;
  if (!jn_ber_get(resp.buf, bend, &bpos, &tag, &vo, &vl) || tag != 0x0A) { JC_SOCK_CLOSE(fd); return; }
  int rc = jn_ber_int(resp.buf + vo, vl);
  if (rc != 0) {
    JC_SOCK_CLOSE(fd);
    if (rc == 49) jn_throw("javax/naming/AuthenticationException", "LDAP authentication failed");
    jn_throw("javax/naming/CommunicationException", "LDAP bind failed");
  }
}

static void jn_ldap_filter(jb2 *out, const char *f) {
  if (!f) f = "(objectClass=*)";
  while (*f == ' ') f++;
  if (*f != '(') { jb2_tlv(out, 0x87, "objectClass", 11); return; }
  const char *end = f + strlen(f);
  if (end > f && end[-1] == ')') end--;
  const char *p = f + 1;
  if (*p == '&' || *p == '|' || *p == '!') {
    char op = *p++;
    jb2 inner = {0};
    while (p < end) {
      while (p < end && *p != '(') p++;
      if (p >= end) break;
      int depth = 0; const char *st = p;
      while (p < end) {
        if (*p == '(') depth++;
        else if (*p == ')') { depth--; if (depth == 0) { p++; break; } }
        p++;
      }
      char sub[2048]; int sl = (int)(p - st); if (sl >= (int)sizeof sub) sl = (int)sizeof sub - 1;
      memcpy(sub, st, (size_t)sl); sub[sl] = 0;
      jn_ldap_filter(&inner, sub);
    }
    int tag = op == '&' ? 0xA0 : op == '|' ? 0xA1 : 0xA2;
    jb2_seq(out, tag, &inner);
    return;
  }
  const char *eq = strchr(p, '=');
  if (!eq || eq > end) { jb2_tlv(out, 0x87, "objectClass", 11); return; }
  char attr[512]; int al = (int)(eq - p); if (al > 511) al = 511;
  memcpy(attr, p, (size_t)al); attr[al] = 0;
  const char *v = eq + 1;
  int vlen = (int)(end - v);
  char op = '=';
  if (al > 0 && (attr[al - 1] == '>' || attr[al - 1] == '<' || attr[al - 1] == '~')) {
    op = attr[al - 1];
    attr[--al] = 0;
  }
  if (vlen == 1 && v[0] == '*') {
    jb2_tlv(out, 0x87, attr, al);
    return;
  }
  if (op == '=' && memchr(v, '*', (size_t)vlen)) {
    jb2 seq = {0};
    jb2_tlv(&seq, 0x04, attr, al);
    jb2 parts = {0};
    const char *q = v, *vend = v + vlen;
    int first = 1;
    while (q <= vend) {
      const char *star = memchr(q, '*', (size_t)(vend - q));
      const char *seg_end = star ? star : vend;
      int sl = (int)(seg_end - q);
      if (sl > 0 || !star) {
        int tag = first ? 0x80 : (star ? 0x81 : 0x82);
        if (first && !star) tag = 0x80;
        jb2_tlv(&parts, tag, q, sl);
      }
      first = 0;
      if (!star) break;
      q = star + 1;
    }
    jb2_seq(&seq, 0x30, &parts);
    jb2_seq(out, 0xA4, &seq);
    return;
  }
  int tag = op == '>' ? 0xA5 : op == '<' ? 0xA6 : op == '~' ? 0xA8 : 0xA3;
  jb2 seq = {0};
  jb2_tlv(&seq, 0x04, attr, al);
  jb2_tlv(&seq, 0x04, v, vlen);
  jb2_seq(out, tag, &seq);
}

static int64_t jn_ldap_attrs_from_entry(const uint8_t *p, int len, int off, int *next_off);

typedef struct jn_ldap_entry { int64_t attrs; char *dn; } jn_ldap_entry;

static int64_t jn_ldap_search_entries(const char *host, int port, int64_t env,
                                      const char *base, int scope, const char *filter,
                                      char **req_attrs, int req_count, jn_ldap_entry **out, int *out_count) {
  int fd = jn_ldap_connect(host, port);
  jn_ldap_bind(fd, env);
  jb2 req = {0};
  jb2_oct(&req, 0x04, base ? base : "");
  jb2_int(&req, 0x0A, scope);
  jb2_int(&req, 0x0A, 0);
  jb2_int(&req, 0x02, 0);
  jb2_int(&req, 0x02, 0);
  jb2_tlv(&req, 0x01, (const uint8_t *)"\x00", 1);
  jb2 filt = {0};
  jn_ldap_filter(&filt, filter && *filter ? filter : "(objectClass=*)");
  jb2_put(&req, filt.p, filt.len);
  jb2 attrs = {0};
  if (req_count > 0) {
    for (int i = 0; i < req_count; i++) jb2_oct(&attrs, 0x04, req_attrs[i]);
  } else {
    jb2_oct(&attrs, 0x04, "*");
  }
  jb2_seq(&req, 0x30, &attrs);
  jb2 body = {0};
  jb2_seq(&body, 0x63, &req);
  jb2 msg = {0};
  jb2_int(&msg, 0x02, 2);
  jb2_put(&msg, body.p, body.len);
  jb2 outb = {0};
  jb2_tlv(&outb, 0x30, msg.p, msg.len);
  if (jn_ldap_write(fd, outb.p, outb.len) < 0) { JC_SOCK_CLOSE(fd); jn_throw("javax/naming/CommunicationException", "LDAP search write failed"); }
  int cap = 0, count = 0;
  jn_ldap_entry *entries = NULL;
  for (;;) {
    jbuf resp = {0};
    if (jn_ldap_read_frame(fd, &resp) < 0) break;
    int pos = 0, tag = 0, vo = 0, vl = 0;
    if (!jn_ber_get(resp.buf, resp.len, &pos, &tag, &vo, &vl) || tag != 0x30) break;
    int inner = vo, iend = vo + vl;
    if (!jn_ber_get(resp.buf, iend, &inner, &tag, &vo, &vl) || tag != 0x02) break;
    if (!jn_ber_get(resp.buf, iend, &inner, &tag, &vo, &vl)) break;
    if (tag == 0x64) {
      int ppos = vo, pend = vo + vl;
      if (!jn_ber_get(resp.buf, pend, &ppos, &tag, &vo, &vl) || tag != 0x04) break;
      char *dn = jn_dup_n((const char *)resp.buf + vo, (size_t)vl);
      int64_t attrs = jn_new("javax/naming/directory/BasicAttributes");
      jc_jndi_battrs_init(attrs);
      if (ppos < pend) {
        int atag = 0, avo = 0, avl = 0;
        if (jn_ber_get(resp.buf, pend, &ppos, &atag, &avo, &avl) && atag == 0x30) {
          int ap = avo, aend = avo + avl;
          while (ap < aend) {
            int stag = 0, svo = 0, svl = 0;
            if (!jn_ber_get(resp.buf, aend, &ap, &stag, &svo, &svl) || stag != 0x30) break;
            int sp = svo, send = svo + svl;
            int ttag = 0, tvo = 0, tvl = 0;
            if (!jn_ber_get(resp.buf, send, &sp, &ttag, &tvo, &tvl) || ttag != 0x04) break;
            char *atype = jn_dup_n((const char *)resp.buf + tvo, (size_t)tvl);
            int64_t attr = jn_new("javax/naming/directory/BasicAttribute");
            jc_jndi_battr_init(attr, jn_str(atype));
            if (sp < send) {
              int vtag = 0, vvo = 0, vvl = 0;
              if (jn_ber_get(resp.buf, send, &sp, &vtag, &vvo, &vvl) && (vtag == 0x31 || vtag == 0x30)) {
                int vp = vvo, vend = vvo + vvl;
                while (vp < vend) {
                  int svtag = 0, svvo = 0, svvl = 0;
                  if (!jn_ber_get(resp.buf, vend, &vp, &svtag, &svvo, &svvl)) break;
                  if (svtag != 0x04) continue;
                  char *sv = jn_dup_n((const char *)resp.buf + svvo, (size_t)svvl);
                  jc_jndi_attr_add(attr, jn_str(sv));
                }
              }
            }
            jc_jndi_attrs_put_attr(attrs, attr);
          }
        }
      }
      if (count == cap) {
        int nc = cap ? cap * 2 : 4;
        jn_ldap_entry *ne = (jn_ldap_entry *)GC_MALLOC(sizeof(jn_ldap_entry) * (size_t)nc);
        if (count) memcpy(ne, entries, sizeof(jn_ldap_entry) * (size_t)count);
        entries = ne; cap = nc;
      }
      entries[count].attrs = attrs; entries[count].dn = dn; count++;
    } else if (tag == 0x65) {
      break;
    }
  }
  JC_SOCK_CLOSE(fd);
  if (out) *out = entries;
  if (out_count) *out_count = count;
  return 0;
}

static void jn_ldap_modify_write(const char *host, int port, int64_t env, const char *dn,
                                 int op, int64_t attrs) {
  int fd = jn_ldap_connect(host, port);
  jn_ldap_bind(fd, env);
  jb2 req = {0};
  jb2_oct(&req, 0x04, dn ? dn : "");
  jb2 mods = {0};
  if (attrs) {
    jn_attrs *a = jn_attrs_of(attrs);
    for (int32_t i = 0; i < a->n; i++) {
      jn_attr *at = jn_attr_of(a->attrs[i]);
      char *id = jn_utf8(at->id);
      jb2 one = {0};
      jb2_int(&one, 0x0A, op);
      jb2 pa = {0};
      jb2_oct(&pa, 0x04, id);
      jb2 vals = {0};
      for (int32_t j = 0; j < at->n; j++) {
        int64_t vs = at->vals[j] ? jc_obj_toString(at->vals[j]) : jn_str("");
        jb2_oct(&vals, 0x04, jn_utf8(vs));
      }
      jb2_seq(&pa, 0x31, &vals);
      jb2_put(&one, pa.p, pa.len);
      jb2_seq(&mods, 0x30, &one);
    }
  }
  jb2_put(&req, mods.p, mods.len);
  jb2 body = {0};
  jb2_seq(&body, 0x66, &req);
  jb2 msg = {0};
  jb2_int(&msg, 0x02, 3);
  jb2_put(&msg, body.p, body.len);
  jb2 outb = {0};
  jb2_tlv(&outb, 0x30, msg.p, msg.len);
  jn_ldap_write(fd, outb.p, outb.len);
  jbuf resp = {0};
  jn_ldap_read_frame(fd, &resp);
  JC_SOCK_CLOSE(fd);
}

static void jn_ldap_add_or_delete(const char *host, int port, int64_t env, const char *dn,
                                  int is_add, int64_t attrs) {
  int fd = jn_ldap_connect(host, port);
  jn_ldap_bind(fd, env);
  jb2 req = {0};
  jb2_oct(&req, 0x04, dn ? dn : "");
  if (is_add) {
    jb2 list = {0};
    if (attrs) {
      jn_attrs *a = jn_attrs_of(attrs);
      for (int32_t i = 0; i < a->n; i++) {
        jn_attr *at = jn_attr_of(a->attrs[i]);
        jb2 one = {0};
        jb2_oct(&one, 0x04, jn_utf8(at->id));
        jb2 vals = {0};
        for (int32_t j = 0; j < at->n; j++) jb2_oct(&vals, 0x04, jn_utf8(at->vals[j] ? jc_obj_toString(at->vals[j]) : jn_str("")));
        jb2_seq(&one, 0x31, &vals);
        jb2_seq(&list, 0x30, &one);
      }
    }
    jb2_put(&req, list.p, list.len);
  }
  jb2 body = {0};
  jb2_seq(&body, is_add ? 0x68 : 0x4A, &req);
  jb2 msg = {0};
  jb2_int(&msg, 0x02, 4);
  jb2_put(&msg, body.p, body.len);
  jb2 outb = {0};
  jb2_tlv(&outb, 0x30, msg.p, msg.len);
  jn_ldap_write(fd, outb.p, outb.len);
  jbuf resp = {0};
  jn_ldap_read_frame(fd, &resp);
  JC_SOCK_CLOSE(fd);
}

/* ------------------------------------------------------- providers / context */

extern int64_t jc_rmi_registry_lookup_host(const char *host, int port, const char *name);
extern void jc_rmi_registry_bind_host(const char *host, int port, const char *name, int64_t obj, int rebind);
extern void jc_rmi_registry_unbind_host(const char *host, int port, const char *name);
extern int64_t jc_rmi_registry_list_host(const char *host, int port);

enum {
  JN_OP_LOOKUP = 1, JN_OP_BIND, JN_OP_REBIND, JN_OP_UNBIND, JN_OP_RENAME,
  JN_OP_LIST, JN_OP_LISTBINDINGS, JN_OP_CREATE_SUB, JN_OP_DESTROY_SUB,
  JN_OP_LOOKUP_LINK,
  JN_OP_GET_ATTRS, JN_OP_BIND_ATTRS, JN_OP_REBIND_ATTRS, JN_OP_CREATE_SUB_ATTRS,
  JN_OP_SEARCH, JN_OP_MODIFY
};

static char *jn_join_dot(const char *base, const char *name);
static char *jn_join_path(const char *base, const char *name) {
  while (base && *base == '/') base++;
  while (name && *name == '/') name++;
  size_t bl = base ? strlen(base) : 0;
  while (bl > 0 && base[bl - 1] == '/') bl--;
  size_t nl = name ? strlen(name) : 0;
  char *out = (char *)GC_MALLOC(bl + nl + 2);
  size_t n = 0;
  if (bl > 0) { memcpy(out, base, bl); n = bl; }
  if (nl > 0) {
    if (n > 0) out[n++] = '/';
    memcpy(out + n, name, nl); n += nl;
  }
  out[n] = 0;
  return out;
}

static char *jn_join_dn(const char *base, const char *name) {
  if (!base || !*base) return jn_dup(name ? name : "");
  if (!name || !*name) return jn_dup(base);
  if (strlen(name) >= strlen(base) && strcasecmp(name + strlen(name) - strlen(base), base) == 0)
    return jn_dup(name);
  size_t nl = strlen(name), bl = strlen(base);
  char *out = (char *)GC_MALLOC(nl + bl + 2);
  memcpy(out, name, nl);
  out[nl] = ',';
  memcpy(out + nl + 1, base, bl + 1);
  return out;
}

static char *jn_query_escape(const char *s) {
  if (!s) return jn_dup("");
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n * 3 + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '=' || c == ',') out[k++] = (char)c;
    else { snprintf(out + k, 4, "%%%02X", c); k += 3; }
  }
  out[k] = 0;
  return out;
}

static char *jn_query_unescape(const char *s) {
  if (!s) return jn_dup("");
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '%' && i + 2 < n && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
      int v = 0;
      for (int j = 1; j <= 2; j++) {
        char c = s[i + j];
        v = v * 16 + (isdigit((unsigned char)c) ? c - '0' : (tolower((unsigned char)c) - 'a' + 10));
      }
      out[k++] = (char)v; i += 2;
    } else out[k++] = s[i];
  }
  out[k] = 0;
  return out;
}

static int jn_dns_build_attrs(const char *host, int port, const char *domain, int64_t reqAttrs, int64_t *outAttrs) {
  int64_t attrs = jn_new("javax/naming/directory/BasicAttributes");
  jc_jndi_battrs_init(attrs);
  static const char *defs[] = {"A", "AAAA", "MX", "TXT", "NS", "CNAME", "PTR", "SRV"};
  const char **types = defs; int n = 8;
  char **heap = NULL;
  if (reqAttrs != 0) {
    jc_array *a = (jc_array *)(intptr_t)reqAttrs;
    if (a->length > 0) {
      heap = (char **)GC_MALLOC(sizeof(char *) * (size_t)a->length);
      for (int32_t i = 0; i < a->length; i++) {
        int64_t s = ((int64_t *)(a->data))[i];
        heap[i] = jn_utf8(s);
      }
      types = (const char **)heap; n = a->length;
    }
  }
  char server[256]; int sport = 53;
  if (host && *host) snprintf(server, sizeof server, "%s", host);
  else jn_dns_server(server, sizeof server, &sport);
  if (port > 0) sport = port;
  for (int i = 0; i < n; i++) {
    jn_strs vals = {0};
    int rc = jn_dns_query(server, sport, domain, types[i], &vals);
    if (rc != 0) continue;
    if (vals.n == 0) continue;
    int64_t attr = jn_new("javax/naming/directory/BasicAttribute");
    jc_jndi_battr_init(attr, jn_str(types[i]));
    for (int j = 0; j < vals.n; j++) jc_jndi_attr_add(attr, jn_str(vals.v[j]));
    jc_jndi_attrs_put_attr(attrs, attr);
  }
  *outAttrs = attrs;
  return 1;
}

static void jn_ldap_parse_url_params(char *base, char *rel, char **out_dn, char **out_attrs,
                                     int *out_scope, char **out_filter) {
  char *raw = NULL;
  char *bp = base && *base ? jn_dup(base) : jn_dup("");
  char *q = strchr(bp, '?');
  char *params = NULL;
  if (q) { *q = 0; params = q + 1; }
  char *rp = rel && *rel ? jn_dup(rel) : jn_dup("");
  char *rq = strchr(rp, '?');
  if (rq) { *rq = 0; params = rq + 1; }
  raw = jn_join_dn(bp, rp);
  *out_dn = raw;
  *out_attrs = NULL;
  *out_scope = 2;
  *out_filter = jn_dup("(objectClass=*)");
  if (params && *params) {
    char *p = params;
    char *a1 = strchr(p, '?');
    if (a1) *a1++ = 0;
    *out_attrs = jn_dup(p);
    if (a1) {
      char *a2 = strchr(a1, '?');
      if (a2) *a2++ = 0;
      if (!strcasecmp(a1, "base") || !strcasecmp(a1, "OBJECT")) *out_scope = 0;
      else if (!strcasecmp(a1, "one") || !strcasecmp(a1, "ONELEVEL")) *out_scope = 1;
      else *out_scope = 2;
      if (a2 && *a2) {
        char *f = jn_query_unescape(a2);
        if (f[0]) { *out_filter = f; }
      }
    }
  }
}

static void jn_ldap_req_attrs(char *attrSpec, char ***out, int *count) {
  *out = NULL; *count = 0;
  if (!attrSpec || !*attrSpec) return;
  int n = 1;
  for (char *p = attrSpec; *p; p++) if (*p == ',') n++;
  char **arr = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  int c = 0;
  char *p = attrSpec;
  while (*p) {
    char *comma = strchr(p, ',');
    if (comma) *comma = 0;
    if (*p) arr[c++] = p;
    if (!comma) break;
    p = comma + 1;
  }
  *out = arr; *count = c;
}

static int64_t jn_ldap_search_enum(const char *host, int port, int64_t env,
                                   const char *dn, int scope, const char *filter,
                                   char **attrs, int attrCount, int bindings) {
  jn_ldap_entry *entries = NULL; int count = 0;
  jn_ldap_search_entries(host, port, env, dn, scope, filter, attrs, attrCount, &entries, &count);
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int i = 0; i < count; i++) {
    int64_t o;
    if (bindings) {
      int64_t ctxObj = jn_make_builtin_ctx(JN_KIND_LDAP, env, NULL);
      jn_ctx *nc = jn_ctx_of(ctxObj);
      nc->host = jn_dup(host); nc->port = port; nc->base = jn_dup(entries[i].dn);
      o = jn_new("javax/naming/Binding");
      jc_jndi_binding_init(o, jn_str(entries[i].dn), ctxObj);
    } else {
      o = jn_new("javax/naming/directory/SearchResult");
      jc_jndi_sr_init(o, jn_str(entries[i].dn), 0, entries[i].attrs);
    }
    jc_list_add(list, o);
  }
  return jn_enum_from_list(list);
}

static int64_t jn_builtin_get_attrs(jn_ctx *c, int64_t env, const char *rel, int64_t reqAttrs) {
  if (c->kind == JN_KIND_DNS) {
    char *domain = jn_join_dot(c->base, rel);
    int64_t attrs = 0;
    if (!domain || !*domain) jn_throw("javax/naming/NameNotFoundException", "empty DNS name");
    jn_dns_build_attrs(c->host, c->port, domain, reqAttrs, &attrs);
    if (jc_jndi_attrs_size(attrs) == 0) jn_throw("javax/naming/NameNotFoundException", domain);
    return attrs;
  }
  if (c->kind == JN_KIND_LDAP) {
    char *dn = NULL, *attrSpec = NULL, *filter = NULL; int scope = 2;
    jn_ldap_parse_url_params(c->base, (char *)rel, &dn, &attrSpec, &scope, &filter);
    char **attrs = NULL; int count = 0;
    if (reqAttrs) {
      jc_array *a = (jc_array *)(intptr_t)reqAttrs;
      if (a->length > 0) {
        attrs = (char **)GC_MALLOC(sizeof(char *) * (size_t)a->length);
        for (int32_t i = 0; i < a->length; i++) attrs[i] = jn_utf8(((int64_t *)(a->data))[i]);
        count = a->length;
      }
    }
    jn_ldap_entry *entries = NULL; int n = 0;
    jn_ldap_search_entries(c->host && *c->host ? c->host : "localhost", c->port ? c->port : 389,
                           env, dn, 0, "(objectClass=*)", attrs, count, &entries, &n);
    if (n == 0) jn_throw("javax/naming/NameNotFoundException", dn);
    return entries[0].attrs;
  }
  jn_throw("javax/naming/OperationNotSupportedException", "getAttributes");
  return 0;
}

static char *jn_join_dot(const char *base, const char *name) {
  const char *b = base ? base : "";
  const char *n = name ? name : "";
  while (*b == '.') b++;
  while (*n == '.') n++;
  size_t bl = strlen(b), nl = strlen(n);
  while (bl > 0 && b[bl - 1] == '.') bl--;
  if (bl == 0) return jn_dup(n);
  if (nl == 0) return jn_dup(b);
  if (nl >= bl && strcasecmp(n + nl - bl, b) == 0) return jn_dup(n);
  char *out = (char *)GC_MALLOC(bl + nl + 2);
  memcpy(out, n, nl); out[nl] = '.'; memcpy(out + nl + 1, b, bl + 1);
  return out;
}

static int64_t jn_builtin_search(jn_ctx *c, int64_t env, const char *rel, int64_t filterAttrs,
                                 int64_t reqAttrs, int64_t scObj, int bindings) {
  if (c->kind == JN_KIND_LDAP) {
    char *dn = NULL, *attrSpec = NULL, *filter = NULL; int scope = 2;
    jn_ldap_parse_url_params(c->base, (char *)rel, &dn, &attrSpec, &scope, &filter);
    if (filterAttrs) {
      /* Search filter supplied as Attributes: use equality filter. */
      jn_attrs *fa = jn_attrs_of(filterAttrs);
      if (fa->n > 0) {
        int64_t id = jn_attr_of(fa->attrs[0])->id;
        jn_attr *at = jn_attr_of(fa->attrs[0]);
        if (at->n > 0) {
          int64_t sb = jc_sb_new();
          jc_sb_append_char(sb, '(');
          jc_sb_append_str(sb, id);
          jc_sb_append_char(sb, '=');
          jc_sb_append_obj(sb, at->vals[0]);
          jc_sb_append_char(sb, ')');
          filter = jn_utf8(jc_sb_to_string(sb));
        }
      }
    }
    if (scObj) {
      scope = jc_jndi_sc_getScope(scObj);
      int64_t sa = jc_jndi_sc_getAttrs(scObj);
      if (sa && reqAttrs == 0) reqAttrs = sa;
    }
    char **attrs = NULL; int count = 0;
    if (reqAttrs) {
      jc_array *a = (jc_array *)(intptr_t)reqAttrs;
      if (a->length > 0) {
        attrs = (char **)GC_MALLOC(sizeof(char *) * (size_t)a->length);
        for (int32_t i = 0; i < a->length; i++) attrs[i] = jn_utf8(((int64_t *)(a->data))[i]);
        count = a->length;
      }
    }
    return jn_ldap_search_enum(c->host && *c->host ? c->host : "localhost", c->port ? c->port : 389,
                               env, dn, scope, filter, attrs, count, bindings);
  }
  if (c->kind == JN_KIND_DNS) {
    char *domain = jn_join_dot(c->base, rel);
    int64_t attrs = 0;
    jn_dns_build_attrs(c->host, c->port, domain, reqAttrs, &attrs);
    int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
    int64_t sr = jn_new("javax/naming/directory/SearchResult");
    int64_t obj = 0;
    if (jc_jndi_attrs_size(attrs) > 0) {
      int64_t a0 = jc_jndi_attrs_getAll(attrs);
      if (jc_jndi_enum_hasMore(a0)) {
        int64_t attr = jc_jndi_enum_next(a0);
        if (jc_jndi_attr_size(attr) > 0) obj = jn_str(jn_utf8(jc_jndi_attr_get(attr, 0)));
      }
    }
    jc_jndi_sr_init(sr, jn_str(domain), obj, attrs);
    jc_list_add(list, sr);
    return jn_enum_from_list(list);
  }
  jn_throw("javax/naming/OperationNotSupportedException", "search");
  return 0;
}

static int64_t jn_ctx_dispatch(int64_t self, int op, int is_str, int64_t nameVal, int64_t arg1, int64_t arg2) {
  if (self == 0) jc_throw_null();
  int self_initial = jn_is_initial_obj(self);
  int self_jndi = jn_is_jndi_ctx_obj(self);
  if (!self_initial && !self_jndi) {
    /* Custom Context implementation: dispatch directly. */
    const char *mname = "lookup"; const char *desc = is_str ? "(Ljava/lang/String;)Ljava/lang/Object;" : "(Ljavax/naming/Name;)Ljava/lang/Object;";
    int64_t args[4]; int n = 0;
    switch (op) {
      case JN_OP_LOOKUP: mname = "lookup"; break;
      case JN_OP_LOOKUP_LINK: mname = "lookupLink"; break;
      case JN_OP_BIND: mname = "bind"; desc = is_str ? "(Ljava/lang/String;Ljava/lang/Object;)V" : "(Ljavax/naming/Name;Ljava/lang/Object;)V"; break;
      case JN_OP_REBIND: mname = "rebind"; desc = is_str ? "(Ljava/lang/String;Ljava/lang/Object;)V" : "(Ljavax/naming/Name;Ljava/lang/Object;)V"; break;
      case JN_OP_UNBIND: mname = "unbind"; desc = is_str ? "(Ljava/lang/String;)V" : "(Ljavax/naming/Name;)V"; break;
      case JN_OP_RENAME: mname = "rename"; desc = is_str ? "(Ljava/lang/String;Ljava/lang/String;)V" : "(Ljavax/naming/Name;Ljavax/naming/Name;)V"; break;
      case JN_OP_LIST: mname = "list"; desc = is_str ? "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;" : "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;"; break;
      case JN_OP_LISTBINDINGS: mname = "listBindings"; desc = is_str ? "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;" : "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;"; break;
      case JN_OP_CREATE_SUB: mname = "createSubcontext"; desc = is_str ? "(Ljava/lang/String;)Ljavax/naming/Context;" : "(Ljavax/naming/Name;)Ljavax/naming/Context;"; break;
      case JN_OP_DESTROY_SUB: mname = "destroySubcontext"; desc = is_str ? "(Ljava/lang/String;)V" : "(Ljavax/naming/Name;)V"; break;
      default: jn_throw("javax/naming/OperationNotSupportedException", "context operation"); return 0;
    }
    args[n++] = nameVal;
    if (op == JN_OP_BIND || op == JN_OP_REBIND || op == JN_OP_RENAME) args[n++] = arg1;
    return jn_call_ctx(self, mname, desc, n, args, 1);
  }

  int have_url = 0; int kind = 0; char *host = NULL; int port = 0; char *rel = NULL;
  int64_t env = jn_map_new();
  jn_ctx *c = NULL;
  if (self_initial) {
    jn_ctx *ic = jn_ctx_of(self);
    env = ic->env ? ic->env : env;
  } else {
    c = jn_ctx_of(self);
    env = c->env ? c->env : env;
  }

  if (is_str && jn_scheme_of(nameVal) != NULL) {
    const char *sc = jn_scheme_of(nameVal);
    char scheme[32] = {0}, h[512] = {0}; int p = 0; char *rest = NULL;
    if (jn_parse_scheme_url(jn_utf8(nameVal), scheme, sizeof scheme, h, sizeof h, &p, &rest)) {
      if (strcmp(scheme, "rmi") == 0) kind = JN_KIND_RMI;
      else if (strcmp(scheme, "dns") == 0) kind = JN_KIND_DNS;
      else if (strcmp(scheme, "ldap") == 0 || strcmp(scheme, "ldaps") == 0) kind = JN_KIND_LDAP;
      else kind = 0;
      if (kind != 0) {
        have_url = 1;
        if (!h[0]) strcpy(h, kind == JN_KIND_DNS ? "" : "localhost");
        host = jn_dup(h);
        port = p ? p : (kind == JN_KIND_RMI ? 1099 : kind == JN_KIND_DNS ? 53 : 389);
        rel = rest ? rest : jn_dup("");
      } else {
        int64_t uc = jn_url_context(sc, env);
        if (uc != 0) return jn_ctx_dispatch(uc, op, is_str, nameVal, arg1, arg2);
      }
    }
  }
  if (!have_url) {
    if (self_initial) {
      int64_t target = jn_resolve_default(self);
      if (target == 0) return 0;
      if (!jn_is_jndi_ctx_obj(target)) return jn_ctx_dispatch(target, op, is_str, nameVal, arg1, arg2);
      c = jn_ctx_of(target);
      env = c->env ? c->env : env;
    }
    if (c == NULL) jn_throw("javax/naming/NoInitialContextException", "no initial context");
    if (!c->kind || c->kind == JN_KIND_NONE) {
      if (c->ctx && !jn_is_jndi_ctx_obj(c->ctx) && self_initial)
        return jn_ctx_dispatch(c->ctx, op, is_str, nameVal, arg1, arg2);
      jn_throw("javax/naming/NoInitialContextException", "no provider context");
    }
    kind = c->kind;
    host = c->host;
    port = c->port;
    rel = is_str ? jn_utf8(nameVal) : jn_utf8(jn_to_name_str(nameVal));
    if (!rel) rel = jn_dup("");
    if (c->base && *c->base && (kind == JN_KIND_RMI || kind == JN_KIND_DNS)) {
      /* base is a prefix applied by the provider; handled below via c->base */
    }
  } else if (kind == JN_KIND_DNS || kind == JN_KIND_LDAP) {
    if (kind == JN_KIND_DNS) rel = jn_dup(rel);
  }

  if (kind == JN_KIND_RMI) {
    char *base = have_url ? "" : (c->base ? c->base : "");
    char *path = jn_join_path(base, rel);
    switch (op) {
      case JN_OP_LOOKUP:
      case JN_OP_LOOKUP_LINK: {
        int64_t v = jc_rmi_registry_lookup_host(host && *host ? host : "localhost", port ? port : 1099, path);
        if (op == JN_OP_LOOKUP_LINK && jn_class_is(v, "javax/naming/LinkRef")) {
          int64_t ln = jc_jndi_linkref_getLinkName(v);
          if (ln) return jn_ctx_dispatch(self, JN_OP_LOOKUP, 1, ln, 0, 0);
        }
        return jn_factory_object(v, nameVal, self, env, 0, 0);
      }
      case JN_OP_BIND:
      case JN_OP_REBIND:
        if (arg1 == 0) jc_throw_null();
        jc_rmi_registry_bind_host(host && *host ? host : "localhost", port ? port : 1099, path, arg1, op == JN_OP_REBIND);
        return 0;
      case JN_OP_UNBIND:
        jc_rmi_registry_unbind_host(host && *host ? host : "localhost", port ? port : 1099, path);
        return 0;
      case JN_OP_LIST:
      case JN_OP_LISTBINDINGS: {
        int64_t arr = jc_rmi_registry_list_host(host && *host ? host : "localhost", port ? port : 1099);
        jc_array *a = (jc_array *)(intptr_t)arr;
        int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
        char *prefix = (have_url ? "" : (c->base ? c->base : ""));
        while (*prefix == '/') prefix++;
        size_t plen = strlen(prefix);
        for (int32_t i = 0; a && i < a->length; i++) {
          int64_t s = ((int64_t *)(a->data))[i];
          char *name = jn_utf8(s);
          if (plen > 0) {
            if (strncmp(name, prefix, plen) != 0) continue;
            name += plen;
            if (*name == '/') name++;
          }
          int64_t o;
          if (op == JN_OP_LISTBINDINGS) {
            int64_t val = jc_rmi_registry_lookup_host(host && *host ? host : "localhost", port ? port : 1099, jn_join_path(prefix, name));
            o = jn_new("javax/naming/Binding");
            jc_jndi_binding_init(o, jn_str(name), val);
          } else {
            o = jn_new("javax/naming/NameClassPair");
            jc_jndi_ncp_init(o, jn_str(name), jn_str("java.lang.Object"));
          }
          jc_list_add(list, o);
        }
        return jn_enum_from_list(list);
      }
      case JN_OP_RENAME:
      case JN_OP_CREATE_SUB:
      case JN_OP_DESTROY_SUB:
        jn_throw("javax/naming/OperationNotSupportedException", "operation not supported by RMI provider");
        return 0;
      default:
        jn_throw("javax/naming/OperationNotSupportedException", "RMI context operation");
        return 0;
    }
  }

  if (kind == JN_KIND_DNS) {
    char *base = have_url ? "" : (c && c->base ? c->base : "");
    char *domain = jn_join_dot(base, rel);
    int64_t env2 = env;
    (void)env2;
    switch (op) {
      case JN_OP_LOOKUP:
      case JN_OP_LOOKUP_LINK: {
        int64_t attrs = 0;
        jn_dns_build_attrs(host, port, domain, 0, &attrs);
        int64_t en = jc_jndi_attrs_getAll(attrs);
        while (jc_jndi_enum_hasMore(en)) {
          int64_t attr = jc_jndi_enum_next(en);
          if (jc_jndi_attr_size(attr) > 0) return jn_str(jn_utf8(jc_jndi_attr_get(attr, 0)));
        }
        jn_throw("javax/naming/NameNotFoundException", domain);
        return 0;
      }
      case JN_OP_LIST:
      case JN_OP_LISTBINDINGS:
      case JN_OP_BIND:
      case JN_OP_REBIND:
      case JN_OP_UNBIND:
      case JN_OP_RENAME:
      case JN_OP_CREATE_SUB:
      case JN_OP_DESTROY_SUB:
        jn_throw("javax/naming/OperationNotSupportedException", "DNS provider is read-only");
        return 0;
      default:
        jn_throw("javax/naming/OperationNotSupportedException", "DNS context operation");
        return 0;
    }
  }

  if (kind == JN_KIND_LDAP) {
    char *base = have_url ? "" : (c && c->base ? c->base : "");
    char *dn = NULL, *attrSpec = NULL, *filter = NULL; int scope = 2;
    jn_ldap_parse_url_params(base, rel, &dn, &attrSpec, &scope, &filter);
    switch (op) {
      case JN_OP_LOOKUP:
      case JN_OP_LOOKUP_LINK: {
        jn_ldap_entry *entries = NULL; int count = 0;
        jn_ldap_search_entries(host && *host ? host : "localhost", port ? port : 389, env,
                               dn, 0, "(objectClass=*)", NULL, 0, &entries, &count);
        if (count == 0) jn_throw("javax/naming/NameNotFoundException", dn);
        int64_t ctxObj = jn_make_builtin_ctx(JN_KIND_LDAP, env, NULL);
        jn_ctx *nc = jn_ctx_of(ctxObj);
        nc->host = jn_dup(host && *host ? host : "localhost"); nc->port = port ? port : 389;
        nc->base = jn_dup(entries[0].dn ? entries[0].dn : dn);
        return ctxObj;
      }
      case JN_OP_BIND:
      case JN_OP_REBIND:
        if (arg1 == 0) jc_throw_null();
        jn_ldap_add_or_delete(host && *host ? host : "localhost", port ? port : 389, env, dn, 1, 0);
        return 0;
      case JN_OP_UNBIND:
      case JN_OP_DESTROY_SUB:
        jn_ldap_add_or_delete(host && *host ? host : "localhost", port ? port : 389, env, dn, 0, 0);
        return 0;
      case JN_OP_CREATE_SUB: {
        jn_ldap_add_or_delete(host && *host ? host : "localhost", port ? port : 389, env, dn, 1, 0);
        int64_t ctxObj = jn_make_builtin_ctx(JN_KIND_LDAP, env, NULL);
        jn_ctx *nc = jn_ctx_of(ctxObj);
        nc->host = jn_dup(host && *host ? host : "localhost"); nc->port = port ? port : 389;
        nc->base = jn_dup(dn);
        return ctxObj;
      }
      case JN_OP_RENAME:
      case JN_OP_LIST:
      case JN_OP_LISTBINDINGS:
        jn_throw("javax/naming/OperationNotSupportedException", "LDAP context operation");
        return 0;
      default:
        jn_throw("javax/naming/OperationNotSupportedException", "LDAP context operation");
        return 0;
    }
  }
  jn_throw("javax/naming/OperationNotSupportedException", "unknown provider");
  return 0;
}

static int64_t jn_ctx_pick_target(int64_t self, int is_str, int64_t nameVal,
                                  int *kind, char **host, int *port, char **rel,
                                  int64_t *envOut, jn_ctx **cOut) {
  int have_url = 0;
  jn_ctx *ic = jn_ctx_of(self);
  int64_t env = ic->env ? ic->env : jn_map_new();
  *envOut = env;
  *cOut = NULL;
  if (is_str && jn_scheme_of(nameVal) != NULL) {
    const char *sc = jn_scheme_of(nameVal);
    char scheme[32] = {0}, h[512] = {0}; int p = 0; char *rest = NULL;
    if (jn_parse_scheme_url(jn_utf8(nameVal), scheme, sizeof scheme, h, sizeof h, &p, &rest)) {
      int k = 0;
      if (strcmp(scheme, "rmi") == 0) k = JN_KIND_RMI;
      else if (strcmp(scheme, "dns") == 0) k = JN_KIND_DNS;
      else if (strcmp(scheme, "ldap") == 0 || strcmp(scheme, "ldaps") == 0) k = JN_KIND_LDAP;
      if (k) {
        have_url = 1; *kind = k;
        *host = jn_dup(h[0] ? h : (k == JN_KIND_DNS ? "" : "localhost"));
        *port = p ? p : (k == JN_KIND_RMI ? 1099 : k == JN_KIND_DNS ? 53 : 389);
        *rel = rest ? rest : jn_dup("");
      } else {
        int64_t uc = jn_url_context(sc, env);
        if (uc) {
          *kind = -1; *host = NULL; *port = 0; *rel = NULL; *cOut = (jn_ctx *)0;
          /* return URL context through cOut pointer slot hack avoided: mark kind -2 */
          *kind = -2;
          *cOut = (jn_ctx *)(intptr_t)uc;
          return -1;
        }
      }
    }
  }
  if (!have_url) {
    int64_t target = self;
    if (jn_is_initial_obj(self)) {
      target = jn_resolve_default(self);
      if (target == 0) return 0;
      if (!jn_is_jndi_ctx_obj(target)) {
        *kind = -2; *cOut = (jn_ctx *)(intptr_t)target; return -1;
      }
    }
    if (!jn_is_jndi_ctx_obj(target)) {
      *kind = -2; *cOut = (jn_ctx *)(intptr_t)target; return -1;
    }
    jn_ctx *c = jn_ctx_of(target);
    *cOut = c;
    *envOut = c->env ? c->env : env;
    if (!c->kind) jn_throw("javax/naming/NoInitialContextException", "no provider context");
    *kind = c->kind;
    *host = c->host;
    *port = c->port;
    *rel = is_str ? jn_utf8(nameVal) : jn_utf8(jn_to_name_str(nameVal));
    if (!*rel) *rel = jn_dup("");
  }
  return 1;
}

static int64_t jn_dir_get_attrs_dispatch(int64_t self, int is_str, int64_t nameVal, int64_t reqAttrs) {
  if (self == 0) jc_throw_null();
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[2]; int n = 0; args[n++] = nameVal;
    if (reqAttrs) args[n++] = reqAttrs;
    const char *desc = is_str
        ? (reqAttrs ? "(Ljava/lang/String;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;" : "(Ljava/lang/String;)Ljavax/naming/directory/Attributes;")
        : (reqAttrs ? "(Ljavax/naming/Name;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;" : "(Ljavax/naming/Name;)Ljavax/naming/directory/Attributes;");
    return jn_call_dir(self, "getAttributes", desc, n, args, 1);
  }
  int kind = 0; char *host = NULL; int port = 0; char *rel = NULL; int64_t env = 0; jn_ctx *c = NULL;
  int rc = jn_ctx_pick_target(self, is_str, nameVal, &kind, &host, &port, &rel, &env, &c);
  if (rc < 0) {
    int64_t obj = (int64_t)(intptr_t)c;
    int64_t args[4]; int n = 0; args[n++] = nameVal;
    if (reqAttrs) args[n++] = reqAttrs;
    const char *desc;
    if (is_str) desc = reqAttrs ? "(Ljava/lang/String;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;" : "(Ljava/lang/String;)Ljavax/naming/directory/Attributes;";
    else desc = reqAttrs ? "(Ljavax/naming/Name;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;" : "(Ljavax/naming/Name;)Ljavax/naming/directory/Attributes;";
    return jn_call_dir(obj, "getAttributes", desc, n, args, 1);
  }
  if (!c) { /* custom context returned as builtin? */ }
  if (kind == JN_KIND_NONE || kind == JN_KIND_RMI) {
    int64_t args[2];
    if (!jn_is_jndi_ctx_obj(self) && !jn_is_initial_obj(self)) {
      args[0] = jn_str(rel); return jn_call_dir(self, "getAttributes", "(Ljava/lang/String;)Ljavax/naming/directory/Attributes;", 1, args, 1);
    }
    jn_throw("javax/naming/OperationNotSupportedException", "getAttributes");
  }
  if (kind == JN_KIND_LDAP && c == NULL) {
    /* URL context: build a temporary stack ctx */
    jn_ctx tmp; memset(&tmp, 0, sizeof tmp);
    tmp.kind = kind; tmp.host = host; tmp.port = port; tmp.base = jn_dup(""); tmp.env = env;
    return jn_builtin_get_attrs(&tmp, env, rel, reqAttrs);
  }
  if (c && (kind == JN_KIND_DNS || kind == JN_KIND_LDAP)) {
    return jn_builtin_get_attrs(c, env, rel, reqAttrs);
  }
  jn_throw("javax/naming/OperationNotSupportedException", "getAttributes");
  return 0;
}

static int64_t jn_dir_search_dispatch(int64_t self, int is_str, int64_t nameVal, int64_t filterAttrs,
                                      int64_t reqAttrs, int64_t scObj, int nargs) {
  if (self == 0) jc_throw_null();
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[4]; int n = 0; args[n++] = nameVal; args[n++] = filterAttrs;
    if (nargs >= 3) args[n++] = reqAttrs;
    if (nargs >= 4) args[n++] = scObj;
    const char *desc;
    if (is_str) desc = nargs == 2 ? "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;" :
      nargs == 3 ? "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;" :
      "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;";
    else desc = nargs == 2 ? "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;" :
      nargs == 3 ? "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;" :
      "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;";
    return jn_call_dir(self, "search", desc, n, args, 1);
  }
  int kind = 0; char *host = NULL; int port = 0; char *rel = NULL; int64_t env = 0; jn_ctx *c = NULL;
  int rc = jn_ctx_pick_target(self, is_str, nameVal, &kind, &host, &port, &rel, &env, &c);
  if (rc < 0) {
    int64_t obj = (int64_t)(intptr_t)c;
    int64_t args[4]; int n = 0; args[n++] = nameVal; args[n++] = filterAttrs;
    if (nargs >= 3) args[n++] = reqAttrs;
    if (nargs >= 4) args[n++] = scObj;
    const char *desc;
    if (is_str) {
      if (nargs == 2) desc = "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;";
      else if (nargs == 3) desc = "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;";
      else desc = "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;";
    } else {
      if (nargs == 2) desc = "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;";
      else if (nargs == 3) desc = "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;";
      else desc = "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;";
    }
    return jn_call_dir(obj, "search", desc, n, args, 1);
  }
  if (!c) {
    jn_ctx tmp; memset(&tmp, 0, sizeof tmp);
    tmp.kind = kind; tmp.host = host; tmp.port = port; tmp.base = jn_dup(""); tmp.env = env;
    return jn_builtin_search(&tmp, env, rel, filterAttrs, reqAttrs, scObj, 0);
  }
  if (kind == JN_KIND_DNS || kind == JN_KIND_LDAP)
    return jn_builtin_search(c, env, rel, filterAttrs, reqAttrs, scObj, 0);
  jn_throw("javax/naming/OperationNotSupportedException", "search");
  return 0;
}

/* Public Context entry points */
int64_t jc_jndi_ctx_lookup_str(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LOOKUP, 1, n, 0, 0); }
int64_t jc_jndi_ctx_lookup_name(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LOOKUP, 0, n, 0, 0); }
void jc_jndi_ctx_bind_str(int64_t self, int64_t n, int64_t o) { jn_ctx_dispatch(self, JN_OP_BIND, 1, n, o, 0); }
void jc_jndi_ctx_bind_name(int64_t self, int64_t n, int64_t o) { jn_ctx_dispatch(self, JN_OP_BIND, 0, n, o, 0); }
void jc_jndi_ctx_rebind_str(int64_t self, int64_t n, int64_t o) { jn_ctx_dispatch(self, JN_OP_REBIND, 1, n, o, 0); }
void jc_jndi_ctx_rebind_name(int64_t self, int64_t n, int64_t o) { jn_ctx_dispatch(self, JN_OP_REBIND, 0, n, o, 0); }
void jc_jndi_ctx_unbind_str(int64_t self, int64_t n) { jn_ctx_dispatch(self, JN_OP_UNBIND, 1, n, 0, 0); }
void jc_jndi_ctx_unbind_name(int64_t self, int64_t n) { jn_ctx_dispatch(self, JN_OP_UNBIND, 0, n, 0, 0); }
void jc_jndi_ctx_rename_str(int64_t self, int64_t a, int64_t b) { jn_ctx_dispatch(self, JN_OP_RENAME, 1, a, b, 0); }
void jc_jndi_ctx_rename_name(int64_t self, int64_t a, int64_t b) { jn_ctx_dispatch(self, JN_OP_RENAME, 0, a, b, 0); }
int64_t jc_jndi_ctx_list_str(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LIST, 1, n, 0, 0); }
int64_t jc_jndi_ctx_list_name(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LIST, 0, n, 0, 0); }
int64_t jc_jndi_ctx_listBindings_str(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LISTBINDINGS, 1, n, 0, 0); }
int64_t jc_jndi_ctx_listBindings_name(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LISTBINDINGS, 0, n, 0, 0); }
void jc_jndi_ctx_destroySub_str(int64_t self, int64_t n) { jn_ctx_dispatch(self, JN_OP_DESTROY_SUB, 1, n, 0, 0); }
void jc_jndi_ctx_destroySub_name(int64_t self, int64_t n) { jn_ctx_dispatch(self, JN_OP_DESTROY_SUB, 0, n, 0, 0); }
int64_t jc_jndi_ctx_createSub_str(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_CREATE_SUB, 1, n, 0, 0); }
int64_t jc_jndi_ctx_createSub_name(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_CREATE_SUB, 0, n, 0, 0); }
int64_t jc_jndi_ctx_lookupLink_str(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LOOKUP_LINK, 1, n, 0, 0); }
int64_t jc_jndi_ctx_lookupLink_name(int64_t self, int64_t n) { return jn_ctx_dispatch(self, JN_OP_LOOKUP_LINK, 0, n, 0, 0); }

int64_t jc_jndi_ctx_getNameParser_str(int64_t self, int64_t n) {
  (void)self; (void)n;
  int64_t p = jn_new("jc/JndiNameParser");
  jc_jndi_nameparser_init(p);
  return p;
}
int64_t jc_jndi_ctx_getNameParser_name(int64_t self, int64_t n) { return jc_jndi_ctx_getNameParser_str(self, n); }
int64_t jc_jndi_ctx_composeName_str(int64_t self, int64_t n, int64_t p) {
  (void)self;
  if (!n) jc_throw_null();
  int64_t ns = n, ps = p ? p : jn_str("");
  if (!jn_class_is(ns, "java/lang/String")) ns = jn_to_name_str(n);
  if (!jn_class_is(ps, "java/lang/String")) ps = jn_to_name_str(p);
  int64_t sb = jc_sb_new();
  if (ps && jc_str_length(ps) > 0) {
    jc_sb_append_str(sb, ps);
    jc_sb_append_char(sb, '/');
  }
  jc_sb_append_str(sb, ns);
  return jc_sb_to_string(sb);
}
int64_t jc_jndi_ctx_composeName_name(int64_t self, int64_t n, int64_t p) {
  (void)self;
  if (!n) jc_throw_null();
  int64_t out = p ? jc_jndi_name_clone(p) : jn_name_parse("", 1);
  jc_jndi_name_addAll(out, n);
  return out;
}
int64_t jc_jndi_ctx_addEnv(int64_t self, int64_t k, int64_t v) {
  if (!k) jc_throw_null();
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[2] = {k, v};
    return jn_call_ctx(self, "addToEnvironment", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", 2, args, 1);
  }
  jn_ctx *c = jn_ctx_of(self);
  if (c->ctx && !jn_is_jndi_ctx_obj(c->ctx)) {
    int64_t args[2] = {k, v};
    return jn_call_ctx(c->ctx, "addToEnvironment", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", 2, args, 1);
  }
  if (!c->env) c->env = jn_map_new();
  int64_t old = jc_map_get(c->env, k);
  jc_map_put(c->env, k, v);
  return old;
}
int64_t jc_jndi_ctx_removeEnv(int64_t self, int64_t k) {
  if (!k) jc_throw_null();
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[1] = {k};
    return jn_call_ctx(self, "removeFromEnvironment", "(Ljava/lang/String;)Ljava/lang/Object;", 1, args, 1);
  }
  jn_ctx *c = jn_ctx_of(self);
  if (c->ctx && !jn_is_jndi_ctx_obj(c->ctx)) {
    int64_t args[1] = {k};
    return jn_call_ctx(c->ctx, "removeFromEnvironment", "(Ljava/lang/String;)Ljava/lang/Object;", 1, args, 1);
  }
  if (!c->env) return 0;
  return jc_map_remove(c->env, k);
}
int64_t jc_jndi_ctx_getEnv(int64_t self) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    return jn_call_ctx(self, "getEnvironment", "()Ljava/util/Hashtable;", 0, NULL, 1);
  }
  jn_ctx *c = jn_ctx_of(self);
  if (c->ctx && !jn_is_jndi_ctx_obj(c->ctx))
    return jn_call_ctx(c->ctx, "getEnvironment", "()Ljava/util/Hashtable;", 0, NULL, 1);
  return jn_map_copy(c->env);
}
void jc_jndi_ctx_close(int64_t self) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    jn_call_ctx(self, "close", "()V", 0, NULL, 0); return;
  }
  jn_ctx *c = jn_ctx_of(self);
  if (c->ctx && !jn_is_jndi_ctx_obj(c->ctx)) jn_call_ctx(c->ctx, "close", "()V", 0, NULL, 0);
  c->closed = 1;
}
int64_t jc_jndi_ctx_getNameInNamespace(int64_t self) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self))
    return jn_call_ctx(self, "getNameInNamespace", "()Ljava/lang/String;", 0, NULL, 1);
  jn_ctx *c = jn_ctx_of(self);
  if (jn_is_initial_obj(self)) {
    if (c->ctx && jn_is_jndi_ctx_obj(c->ctx)) c = jn_ctx_of(c->ctx);
    else if (c->ctx && !jn_is_jndi_ctx_obj(c->ctx))
      return jn_call_ctx(c->ctx, "getNameInNamespace", "()Ljava/lang/String;", 0, NULL, 1);
  }
  return jn_str(c->base ? c->base : "");
}

/* DirContext entry points */
int64_t jc_jndi_dir_getAttributes_str(int64_t self, int64_t n) { return jn_dir_get_attrs_dispatch(self, 1, n, 0); }
int64_t jc_jndi_dir_getAttributes_name(int64_t self, int64_t n) { return jn_dir_get_attrs_dispatch(self, 0, n, 0); }
int64_t jc_jndi_dir_getAttributes_attrs(int64_t self, int64_t n, int64_t attrs) { return jn_dir_get_attrs_dispatch(self, jn_class_is(n, "java/lang/String"), n, attrs); }
int64_t jc_jndi_dir_search_2(int64_t self, int64_t name, int64_t filter) {
  return jn_dir_search_dispatch(self, jn_class_is(name, "java/lang/String"), name, filter, 0, 0, 2);
}
int64_t jc_jndi_dir_search_3(int64_t self, int64_t name, int64_t filter, int64_t attrs) {
  return jn_dir_search_dispatch(self, jn_class_is(name, "java/lang/String"), name, filter, attrs, 0, 3);
}
int64_t jc_jndi_dir_search_4(int64_t self, int64_t name, int64_t filter, int64_t attrs, int64_t sc) {
  return jn_dir_search_dispatch(self, jn_class_is(name, "java/lang/String"), name, filter, attrs, sc, 4);
}

static void jn_dir_bind_common(int64_t self, int is_str, int64_t name, int64_t obj, int64_t attrs, int rebind) {
  if (self == 0) jc_throw_null();
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[3] = {name, obj, attrs};
    const char *desc;
    if (is_str) desc = rebind ? "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"
                              : "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V";
    else desc = rebind ? "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"
                       : "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V";
    jn_call_dir(self, rebind ? "rebind" : "bind", desc, 3, args, 0);
    return;
  }
  int op = rebind ? JN_OP_REBIND : JN_OP_BIND;
  int64_t env = (jn_is_initial_obj(self) ? jn_ctx_of(self)->env : jn_ctx_of(self)->env);
  if (!env) env = jn_map_new();
  int kind = 0; char *host = NULL; int port = 0; char *rel = NULL; int64_t envOut = env; jn_ctx *c = NULL;
  int rc = jn_ctx_pick_target(self, is_str, name, &kind, &host, &port, &rel, &envOut, &c);
  if (rc < 0) {
    int64_t target = (int64_t)(intptr_t)c;
    int64_t args[3] = {name, obj, attrs};
    const char *desc = is_str ? "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"
                              : "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V";
    jn_call_dir(target, rebind ? "rebind" : "bind", desc, 3, args, 0);
    return;
  }
  if (kind == JN_KIND_LDAP) {
    char *dn = NULL, *attrSpec = NULL, *filter = NULL; int scope = 2;
    jn_ldap_parse_url_params((c ? c->base : ""), rel, &dn, &attrSpec, &scope, &filter);
    jn_ldap_add_or_delete(host && *host ? host : "localhost", port ? port : 389, envOut, dn, 1, attrs);
    return;
  }
  /* Delegate other providers to ordinary Context bind/rebind. */
  jn_ctx_dispatch(self, op, is_str, name, obj, 0);
}
void jc_jndi_dir_bind_str(int64_t s, int64_t n, int64_t o, int64_t a) { jn_dir_bind_common(s, 1, n, o, a, 0); }
void jc_jndi_dir_bind_name(int64_t s, int64_t n, int64_t o, int64_t a) { jn_dir_bind_common(s, 0, n, o, a, 0); }
void jc_jndi_dir_rebind_str(int64_t s, int64_t n, int64_t o, int64_t a) { jn_dir_bind_common(s, 1, n, o, a, 1); }
void jc_jndi_dir_rebind_name(int64_t s, int64_t n, int64_t o, int64_t a) { jn_dir_bind_common(s, 0, n, o, a, 1); }

static int64_t jn_dir_create_sub(int64_t self, int is_str, int64_t name, int64_t attrs) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[2] = {name, attrs};
    const char *desc = is_str ? "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;"
                              : "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;";
    return jn_call_dir(self, "createSubcontext", desc, 2, args, 1);
  }
  int kind = 0; char *host = NULL; int port = 0; char *rel = NULL; int64_t env = 0; jn_ctx *c = NULL;
  int rc = jn_ctx_pick_target(self, is_str, name, &kind, &host, &port, &rel, &env, &c);
  if (rc < 0) {
    int64_t target = (int64_t)(intptr_t)c;
    int64_t args[2] = {name, attrs};
    const char *desc = is_str ? "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;"
                              : "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;";
    return jn_call_dir(target, "createSubcontext", desc, 2, args, 1);
  }
  if (kind == JN_KIND_LDAP) {
    char *dn = NULL, *as = NULL, *f = NULL; int scope = 2;
    jn_ldap_parse_url_params(c ? c->base : "", rel, &dn, &as, &scope, &f);
    jn_ldap_add_or_delete(host && *host ? host : "localhost", port ? port : 389, env, dn, 1, attrs);
    int64_t ctxObj = jn_make_builtin_ctx(JN_KIND_LDAP, env, NULL);
    jn_ctx *nc = jn_ctx_of(ctxObj);
    nc->host = jn_dup(host && *host ? host : "localhost"); nc->port = port ? port : 389; nc->base = jn_dup(dn);
    return ctxObj;
  }
  return jn_ctx_dispatch(self, JN_OP_CREATE_SUB, is_str, name, 0, 0);
}
int64_t jc_jndi_dir_createSub_str(int64_t s, int64_t n, int64_t a) { return jn_dir_create_sub(s, 1, n, a); }
int64_t jc_jndi_dir_createSub_name(int64_t s, int64_t n, int64_t a) { return jn_dir_create_sub(s, 0, n, a); }

static int jn_mod_op_to_ldap(int op) {
  if (op == 1) return 0; /* add */
  if (op == 2) return 2; /* replace */
  if (op == 3) return 1; /* remove */
  return op;
}
void jc_jndi_dir_modify_str(int64_t self, int64_t name, int64_t modsArr) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[2] = {name, modsArr};
    jn_call_dir(self, "modifyAttributes", "(Ljava/lang/String;[Ljavax/naming/directory/ModificationItem;)V", 2, args, 0);
    return;
  }
  int kind = 0; char *host = NULL; int port = 0; char *rel = NULL; int64_t env = 0; jn_ctx *c = NULL;
  int rc = jn_ctx_pick_target(self, 1, name, &kind, &host, &port, &rel, &env, &c);
  if (rc < 0) {
    int64_t target = (int64_t)(intptr_t)c;
    int64_t args[2] = {name, modsArr};
    jn_call_dir(target, "modifyAttributes", "(Ljava/lang/String;[Ljavax/naming/directory/ModificationItem;)V", 2, args, 0);
    return;
  }
  if (kind != JN_KIND_LDAP) jn_throw("javax/naming/OperationNotSupportedException", "modifyAttributes");
  char *dn = NULL, *as = NULL, *f = NULL; int scope = 2;
  jn_ldap_parse_url_params(c ? c->base : "", rel, &dn, &as, &scope, &f);
  jc_array *arr = (jc_array *)(intptr_t)modsArr;
  for (int32_t i = 0; arr && i < arr->length; i++) {
    int64_t mi = ((int64_t *)(arr->data))[i];
    int op = jc_jndi_moditem_getOp(mi);
    int64_t attr = jc_jndi_moditem_getAttr(mi);
    int64_t attrs = jn_new("javax/naming/directory/BasicAttributes");
    jc_jndi_battrs_init(attrs);
    jc_jndi_attrs_put_attr(attrs, attr);
    jn_ldap_modify_write(host && *host ? host : "localhost", port ? port : 389, env, dn, jn_mod_op_to_ldap(op), attrs);
  }
}
void jc_jndi_dir_modify_name(int64_t self, int64_t name, int64_t modsArr) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[2] = {name, modsArr};
    jn_call_dir(self, "modifyAttributes", "(Ljavax/naming/Name;[Ljavax/naming/directory/ModificationItem;)V", 2, args, 0);
    return;
  }
  int64_t s = jn_to_name_str(name);
  jc_jndi_dir_modify_str(self, s, modsArr);
}
void jc_jndi_dir_modify_op_str(int64_t self, int64_t name, int32_t op, int64_t attrs) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[3] = {name, jc_box(jc_class_for_name("java/lang/Integer"), op), attrs};
    jn_call_dir(self, "modifyAttributes", "(Ljava/lang/String;I[Ljavax/naming/directory/Attributes;)V", 3, args, 0);
    return;
  }
  int kind = 0; char *host = NULL; int port = 0; char *rel = NULL; int64_t env = 0; jn_ctx *c = NULL;
  int rc = jn_ctx_pick_target(self, 1, name, &kind, &host, &port, &rel, &env, &c);
  if (rc < 0) {
    int64_t target = (int64_t)(intptr_t)c;
    int64_t args[3] = {name, jc_box(jc_class_for_name("java/lang/Integer"), op), attrs};
    jn_call_dir(target, "modifyAttributes", "(Ljava/lang/String;I[Ljavax/naming/directory/Attributes;)V", 3, args, 0);
    return;
  }
  if (kind != JN_KIND_LDAP) jn_throw("javax/naming/OperationNotSupportedException", "modifyAttributes");
  char *dn = NULL, *as = NULL, *f = NULL; int scope = 2;
  jn_ldap_parse_url_params(c ? c->base : "", rel, &dn, &as, &scope, &f);
  jn_ldap_modify_write(host && *host ? host : "localhost", port ? port : 389, env, dn, jn_mod_op_to_ldap(op), attrs);
}
void jc_jndi_dir_modify_op_name(int64_t self, int64_t name, int32_t op, int64_t attrs) {
  if (!jn_is_initial_obj(self) && !jn_is_jndi_ctx_obj(self)) {
    int64_t args[3] = {name, jc_box(jc_class_for_name("java/lang/Integer"), op), attrs};
    jn_call_dir(self, "modifyAttributes", "(Ljavax/naming/Name;I[Ljavax/naming/directory/Attributes;)V", 3, args, 0);
    return;
  }
  jc_jndi_dir_modify_op_str(self, jn_to_name_str(name), op, attrs);
}
int64_t jc_jndi_dir_getSchema_str(int64_t self, int64_t n) {
  (void)self;
  jn_throw("javax/naming/OperationNotSupportedException", "getSchema");
  return 0;
}
int64_t jc_jndi_dir_getSchema_name(int64_t self, int64_t n) {
  (void)self; (void)n;
  jn_throw("javax/naming/OperationNotSupportedException", "getSchema");
  return 0;
}
int64_t jc_jndi_dir_unsupported(int64_t self) {
  (void)self;
  return 0;
}

/* LdapName / Rdn */
typedef struct jn_rdn {
  int32_t n;
  int32_t cap;
  int32_t pad;
  int64_t *types;
  int64_t *vals;
} jn_rdn;

static jn_rdn *jn_rdn_of(int64_t o) {
  if (!o) jc_throw_null();
  jn_rdn **slot = (jn_rdn **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jn_rdn *r = (jn_rdn *)GC_MALLOC(sizeof(jn_rdn));
    memset(r, 0, sizeof *r);
    *slot = r;
  }
  return *slot;
}
static void jn_rdn_push(jn_rdn *r, int64_t type, int64_t val) {
  if (r->n == r->cap) {
    int32_t nc = r->cap ? r->cap * 2 : 4;
    int64_t *nt = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    int64_t *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (r->n) {
      memcpy(nt, r->types, sizeof(int64_t) * (size_t)r->n);
      memcpy(nv, r->vals, sizeof(int64_t) * (size_t)r->n);
    }
    r->types = nt; r->vals = nv; r->cap = nc;
  }
  r->types[r->n] = type;
  r->vals[r->n] = val;
  r->n++;
}
static int jn_hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static char *jn_rdn_unescape(const char *p, size_t len) {
  char *out = (char *)GC_MALLOC(len * 2 + 1);
  size_t n = 0;
  for (size_t i = 0; i < len; i++) {
    if (p[i] == '\\' && i + 1 < len) {
      if (i + 2 < len) {
        int h1 = jn_hexval((unsigned char)p[i + 1]);
        int h2 = jn_hexval((unsigned char)p[i + 2]);
        if (h1 >= 0 && h2 >= 0) {
          out[n++] = (char)((h1 << 4) | h2);
          i += 2;
          continue;
        }
      }
      i++;
      out[n++] = p[i];
    } else {
      out[n++] = p[i];
    }
  }
  out[n] = 0;
  return out;
}
static void jn_sb_append_escaped_value(int64_t sb, int64_t val) {
  if (!val) return;
  int64_t sv = jn_class_is(val, "java/lang/String") ? val : jc_obj_toString(val);
  if (!sv) return;
  const char *p = jn_utf8(sv);
  if (!p) return;
  size_t len = strlen(p);
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c == ',' || c == '=' || c == '+' || c == '<' || c == '>' || c == '#' || c == ';' ||
        c == '"' || c == '\\') {
      jc_sb_append_char(sb, '\\');
    } else if (c == ' ' && (i == 0 || i == len - 1)) {
      jc_sb_append_char(sb, '\\');
    } else if (c == 0) {
      jc_sb_append_str(sb, jn_str("\\00"));
      continue;
    }
    jc_sb_append_char(sb, c);
  }
}
static void jn_rdn_sort(jn_rdn *r) {
  for (int32_t i = 1; i < r->n; i++) {
    int64_t t = r->types[i], v = r->vals[i];
    int32_t j = i - 1;
    while (j >= 0) {
      char *aj = jn_utf8(r->types[j]);
      char *at = jn_utf8(t);
      int cmp = strcasecmp(aj ? aj : "", at ? at : "");
      if (cmp <= 0) break;
      r->types[j + 1] = r->types[j];
      r->vals[j + 1] = r->vals[j];
      j--;
    }
    r->types[j + 1] = t;
    r->vals[j + 1] = v;
  }
}
static void jn_rdn_parse_into(jn_rdn *r, const char *s) {
  r->n = 0;
  if (!s || !*s) jn_throw("javax/naming/InvalidNameException", "Invalid RDN: empty");
  const char *p = s;
  while (*p) {
    const char *start = p;
    while (*p) {
      if (*p == '\\' && p[1]) { p += 2; continue; }
      if (*p == '+') break;
      p++;
    }
    const char *end = p;
    const char *eq = NULL;
    for (const char *q = start; q < end; q++) {
      if (*q == '\\' && q + 1 < end) { q++; continue; }
      if (*q == '=') { eq = q; break; }
    }
    if (!eq || eq == start) jn_throw("javax/naming/InvalidNameException", "Invalid RDN");
    int64_t type = jn_strn(start, (size_t)(eq - start));
    char *uv = jn_rdn_unescape(eq + 1, (size_t)(end - eq - 1));
    int64_t val = jn_str(uv);
    jn_rdn_push(r, type, val);
    if (*p == '+') {
      p++;
      if (!*p) jn_throw("javax/naming/InvalidNameException", "Invalid RDN");
    }
  }
  jn_rdn_sort(r);
}
void jc_jndi_rdn_init_str(int64_t o, int64_t s) {
  jn_rdn *r = jn_rdn_of(o);
  jn_rdn_parse_into(r, jn_utf8(s));
}
void jc_jndi_rdn_init(int64_t o, int64_t type, int64_t val) {
  jn_rdn *r = jn_rdn_of(o);
  r->n = 0;
  jn_rdn_push(r, type, val ? val : jn_str(""));
  jn_rdn_sort(r);
}
int64_t jc_jndi_rdn_getType(int64_t o) {
  jn_rdn *r = jn_rdn_of(o);
  return r->n > 0 ? r->types[0] : jn_str("");
}
int64_t jc_jndi_rdn_getValue(int64_t o) {
  jn_rdn *r = jn_rdn_of(o);
  return r->n > 0 ? r->vals[0] : jn_str("");
}
int32_t jc_jndi_rdn_size(int64_t o) { return jn_rdn_of(o)->n; }
int64_t jc_jndi_rdn_toString(int64_t o) {
  jn_rdn *r = jn_rdn_of(o);
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < r->n; i++) {
    if (i) jc_sb_append_char(sb, '+');
    if (r->types[i]) jc_sb_append_str(sb, r->types[i]);
    jc_sb_append_char(sb, '=');
    jn_sb_append_escaped_value(sb, r->vals[i]);
  }
  return jc_sb_to_string(sb);
}
static int jn_rdn_type_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  char *sa = jn_utf8(a), *sb = jn_utf8(b);
  return strcasecmp(sa ? sa : "", sb ? sb : "") == 0;
}
static int jn_rdn_val_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  if (jn_class_is(a, "java/lang/String") && jn_class_is(b, "java/lang/String"))
    return jc_str_equalsIgnoreCase(a, b) != 0;
  return jn_obj_eq(a, b);
}
int32_t jc_jndi_rdn_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b || !jn_class_is(b, "javax/naming/ldap/Rdn")) return 0;
  jn_rdn *x = jn_rdn_of(a), *y = jn_rdn_of(b);
  if (x->n != y->n) return 0;
  int32_t *used = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(y->n > 0 ? y->n : 1));
  for (int32_t i = 0; i < x->n; i++) {
    int found = 0;
    for (int32_t j = 0; j < y->n; j++) {
      if (used[j]) continue;
      if (jn_rdn_type_eq(x->types[i], y->types[j]) && jn_rdn_val_eq(x->vals[i], y->vals[j])) {
        used[j] = 1; found = 1; break;
      }
    }
    if (!found) return 0;
  }
  return 1;
}
static int32_t jn_lower_hash(int64_t s) {
  if (!s) return 0;
  char *p = jn_class_is(s, "java/lang/String") ? jn_utf8(s) : NULL;
  if (!p) {
    int64_t t = jc_obj_toString(s);
    p = t ? jn_utf8(t) : NULL;
  }
  int32_t h = 0;
  if (p) for (; *p; p++) h = h * 31 + tolower((unsigned char)*p);
  return h;
}
int32_t jc_jndi_rdn_hashCode(int64_t o) {
  jn_rdn *r = jn_rdn_of(o);
  int32_t h = 1;
  for (int32_t i = 0; i < r->n; i++) {
    h = h * 31 + jn_lower_hash(r->types[i]);
    h = h * 31 + jn_lower_hash(r->vals[i]);
  }
  return h;
}
int32_t jc_jndi_rdn_compareTo(int64_t a, int64_t b) {
  return jc_str_compareToIgnoreCase(jc_jndi_rdn_toString(a), jc_jndi_rdn_toString(b));
}

static int64_t jn_rdn_from_segment(const char *p, size_t len) {
  int64_t r = jn_new("javax/naming/ldap/Rdn");
  int64_t s = jn_strn(p, len);
  jc_jndi_rdn_init_str(r, s);
  return r;
}
static int64_t jn_ldap_canonical_rdn(int64_t rdn) {
  return jc_jndi_rdn_toString(rdn);
}
void jc_jndi_ldapname_init(int64_t o) { jc_jndi_name_init(o); }
void jc_jndi_ldapname_init_str(int64_t o, int64_t s) {
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, 0);
  n->sep = ','; n->ldap = 1;
  char *p = jn_utf8(s);
  if (!p || !*p) return;
  size_t maxparts = strlen(p) + 1;
  char **tmp = (char **)GC_MALLOC(sizeof(char *) * maxparts);
  size_t cnt = 0;
  const char *q = p;
  while (*q) {
    const char *start = q;
    while (*q) {
      if (*q == '\\' && q[1]) { q += 2; continue; }
      if (*q == ',') break;
      q++;
    }
    const char *end = q;
    while (start < end && (*start == ' ' || *start == '\t')) start++;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
    if (end > start) {
      int64_t rdn = jn_rdn_from_segment(start, (size_t)(end - start));
      int64_t cs = jn_ldap_canonical_rdn(rdn);
      char *cstr = jn_utf8(cs);
      tmp[cnt++] = jn_dup(cstr ? cstr : "");
    }
    if (*q == ',') { q++; continue; }
    break;
  }
  for (size_t i = cnt; i > 0; i--) jn_name_add_part(n, tmp[i - 1], strlen(tmp[i - 1]));
}
void jc_jndi_ldapname_init_list(int64_t o, int64_t list) {
  jn_name *n = jn_name_of(o);
  jn_name_init_parts(n, 0);
  n->sep = ','; n->ldap = 1;
  jc_list *l = (jc_list *)(intptr_t)list;
  if (!l || l->size == 0) return;
  size_t maxparts = (size_t)l->size;
  char **tmp = (char **)GC_MALLOC(sizeof(char *) * maxparts);
  size_t cnt = 0;
  for (int32_t i = 0; i < l->size; i++) {
    int64_t v = l->elems[i];
    int64_t rdn = jn_class_is(v, "javax/naming/ldap/Rdn") ? v : 0;
    if (!rdn) {
      char *vs = jn_utf8(v);
      rdn = jn_rdn_from_segment(vs ? vs : "", vs ? strlen(vs) : 0);
    }
    int64_t cs = jn_ldap_canonical_rdn(rdn);
    char *cstr = jn_utf8(cs);
    tmp[cnt++] = jn_dup(cstr ? cstr : "");
  }
  for (size_t i = cnt; i > 0; i--) jn_name_add_part(n, tmp[i - 1], strlen(tmp[i - 1]));
}
static int64_t jn_ldap_parse_name(const char *s) {
  int64_t o = jn_new("javax/naming/ldap/LdapName");
  jc_jndi_ldapname_init_str(o, jn_str(s));
  return o;
}
int64_t jc_jndi_ldapname_getRdn(int64_t o, int32_t i) {
  jn_name *n = jn_name_of(o);
  if (i < 0 || i >= n->n) jn_throw("java/lang/IndexOutOfBoundsException", "RDN index");
  const char *part = n->parts[i];
  return jn_rdn_from_segment(part, strlen(part));
}
int64_t jc_jndi_ldapname_getRdns(int64_t o) {
  jn_name *n = jn_name_of(o);
  int64_t list = jn_new("java/util/ArrayList"); jc_list_init(list);
  for (int32_t i = 0; i < n->n; i++) jc_list_add(list, jc_jndi_ldapname_getRdn(o, i));
  return list;
}

int64_t jc_naming_const_string(int32_t id) {
  int n = (int)(sizeof(jn_strings) / sizeof(jn_strings[0]));
  if (id < 0 || id >= n) return jn_str("");
  return jn_str(jn_strings[id]);
}
